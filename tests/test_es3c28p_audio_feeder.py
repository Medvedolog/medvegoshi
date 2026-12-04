"""Host regression tests for the separate ES3C28P I2S service task."""
import _thread
import time
import unittest
from unittest.mock import patch

from ports import es3c28p_audio as audio
from ports import es3c28p_audio_feeder as feeder
from ports import package_es3c28p_app as package
from ports.amoled_v1_audio import V1Audio


class Clock:
    @staticmethod
    def sleep_ms(ms):
        time.sleep(ms / 1000.0)

    @staticmethod
    def ticks_ms():
        return int(time.monotonic() * 1000)

    @staticmethod
    def ticks_diff(a, b):
        return a - b


class FakeBackend:
    def __init__(self):
        self.ligado = True
        self.available = True
        self.native_voice_available = True
        self.busy = False
        self.last_error = None
        self.update_ids = []
        self.sound_calls = []
        self.volumes = []
        self.closed = 0
        self._pa = type("FakePA", (), {"value": lambda self: 1})()
        self._tx = object()
        self._warmup_until = None

    def tocar(self, name):
        self.sound_calls.append(("tocar", name, _thread.get_ident()))
        return True

    def play_pip(self, name):
        self.sound_calls.append(("pip", name, _thread.get_ident()))
        return True

    def set_volume(self, value):
        self.volumes.append((value, _thread.get_ident()))

    def atualizar(self):
        self.update_ids.append(_thread.get_ident())

    def close(self):
        self.available = False
        self.closed += 1


class AudioFeederTests(unittest.TestCase):
    def make_feeder(self, backend=None, period=4):
        backend = backend or FakeBackend()
        service = feeder.AudioFeeder(backend, _thread, Clock(), period)
        self.addCleanup(service.close)
        return service, backend

    def wait_for(self, predicate, timeout=1.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if predicate():
                return
            time.sleep(0.005)
        self.fail("audio service worker did not reach expected state")

    def test_worker_updates_while_game_frame_is_blocked(self):
        service, backend = self.make_feeder()
        main_id = _thread.get_ident()
        # Simulate the old slow drawing loop: no game calls for 120 ms.
        time.sleep(0.12)
        self.assertGreaterEqual(len(backend.update_ids), 3)
        self.assertTrue(all(ident != main_id for ident in backend.update_ids))
        before = len(backend.update_ids)
        service.atualizar()  # compatibility method cannot touch I2S
        time.sleep(0.03)
        self.assertGreater(len(backend.update_ids), before)

    def test_sound_and_pip_are_posted_and_executed_by_worker(self):
        service, backend = self.make_feeder()
        main_id = _thread.get_ident()
        self.assertFalse(service.tocar("../../invalid"))
        self.assertFalse(service.tocar(None))
        self.assertTrue(service.tocar("feliz"))
        self.wait_for(lambda: len(backend.sound_calls) >= 1)
        self.assertEqual(backend.sound_calls[-1][0:2], ("tocar", "feliz"))
        self.assertNotEqual(backend.sound_calls[-1][2], main_id)
        self.assertTrue(service.play_pip("happy"))
        self.wait_for(lambda: len(backend.sound_calls) >= 2)
        self.assertEqual(backend.sound_calls[-1][0:2], ("pip", "happy"))
        self.assertFalse(service.play_pip("no-such-sound"))
        self.assertIs(service._pa, backend._pa)

    def test_volume_is_acknowledged_on_audio_thread(self):
        service, backend = self.make_feeder()
        service.set_volume(audio.VOLUME_REGS[2])
        self.assertEqual(backend.volumes[0][0], audio.VOLUME_REGS[2])
        self.assertNotEqual(backend.volumes[0][1], _thread.get_ident())
        with self.assertRaises(ValueError):
            service.set_volume(65536)
        service.ligado = False
        self.wait_for(lambda: not backend.ligado)
        self.assertFalse(service.tocar("feliz"))
        service.ligado = True
        self.wait_for(lambda: backend.ligado)
        self.assertTrue(service.ligado)

    def test_close_releases_hardware_exactly_once(self):
        service, backend = self.make_feeder()
        self.wait_for(lambda: bool(backend.update_ids))
        service.close()
        self.assertTrue(service._stopped)
        self.assertEqual(backend.closed, 1)
        self.assertFalse(service.available)
        service.close()
        self.assertEqual(backend.closed, 1)

    def test_worker_errors_close_backend_and_surface_error(self):
        backend = FakeBackend()
        def bad_update():
            raise OSError("simulated I2S fault")
        backend.atualizar = bad_update
        service, _ = self.make_feeder(backend)
        self.wait_for(lambda: service._stopped)
        self.assertFalse(service.available)
        self.assertIn("simulated I2S fault", service.last_error)
        self.assertEqual(backend.closed, 1)

    def test_failed_thread_start_preserves_direct_audio(self):
        class BadThreads:
            allocate_lock = staticmethod(_thread.allocate_lock)
            @staticmethod
            def start_new_thread(*_):
                raise OSError("no task slot")

        backend = FakeBackend()
        class Bus:
            def readfrom_mem(self, addr, reg, length):
                return bytes((0x83 if reg == 0xFD else 0x11,))
        class Machine:
            I2S = object()
            class Pin:
                OUT = 1

        with patch.object(audio, "ES3Audio", return_value=backend):
            result = audio.make_audio(
                Bus(), machine_module=Machine, clock=Clock(),
                select_module=object(), native_module=object(),
                thread_module=BadThreads)
        self.assertIs(result, backend)
        self.assertTrue(result.available)

    def test_feeder_telemetry_is_available_in_codec_diagnostics(self):
        service, backend = self.make_feeder()
        backend.busy = True
        self.wait_for(lambda: len(backend.update_ids) >= 3)
        self.assertGreater(service.max_service_gap_ms, 0)
        self.assertEqual(service.service_delays_64ms, 0)
        class Bus:
            def readfrom_mem(self, addr, reg, length):
                return b"\x00"
        data = audio.codec_status(Bus(), service)
        self.assertTrue(data["feeder_threaded"])
        self.assertGreater(data["feeder_max_gap_ms"], 0)
        self.assertEqual(data["feeder_gaps_gt_64ms"], 0)

    def test_board_specific_dma_size_and_distribution(self):
        self.assertEqual(V1Audio.I2S_BUFFER_BYTES, 8192)
        self.assertEqual(audio.ES3Audio.I2S_BUFFER_BYTES, 16384)
        self.assertIn("ports/es3c28p_audio_feeder.py",
                      [dst for _, dst in package.APP_FILES])


if __name__ == "__main__":
    unittest.main()
