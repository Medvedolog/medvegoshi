"""ES3C28P original soundbank and native Pip menu behavior (host only)."""
import os
import pathlib
import tempfile
import unittest
from ports import es3c28p_audio as audio
from ports import es3c28p_soundbank as bank
from ports import es3c28p_home as home
from ports import package_es3c28p_app as package


ROOT = pathlib.Path(__file__).resolve().parents[1]


def fake_audio():
    snd = object.__new__(audio.ES3Audio)
    snd._closed = False
    snd._enabled = True
    snd._pending = None
    snd._active = False
    snd._prime = False
    snd._native = None
    snd._sample_file = None
    snd._stereo = bytearray(audio.FRAMES * audio.FRAME_BYTES)
    snd._mono = bytearray(audio.FRAMES * 2)
    return snd


class SoundbankTests(unittest.TestCase):
    def test_every_checked_in_pcm_asset_is_bounded_and_stereo(self):
        self.assertEqual(len(bank.RAW_NAMES), 12)
        self.assertIn("ports/es3c28p_soundbank.py", [p for p, _ in package.APP_FILES])
        for name in bank.RAW_NAMES:
            with self.subTest(name=name):
                path = ROOT / bank.raw_path(name)
                self.assertTrue(path.is_file())
                self.assertGreater(path.stat().st_size, 0)
                self.assertEqual(path.stat().st_size % 4, 0)
                self.assertLessEqual(path.stat().st_size, bank.MAX_RAW_BYTES)
        self.assertFalse(any(name.startswith("fala") for name in bank.RAW_NAMES))
        self.assertIn("moeda", bank.RAW_NAMES)

    def test_tocar_selects_recorded_effect_and_native_voice(self):
        snd = fake_audio()
        self.assertTrue(snd.tocar("feliz"))
        self.assertEqual(snd._pending, (audio._RAW, "feliz"))
        self.assertTrue(snd.tocar("moeda"))
        self.assertEqual(snd._pending, (audio._RAW, "moeda"))
        self.assertTrue(snd.tocar("pulo"))
        self.assertEqual(snd._pending[0], audio._SEQUENCE)
        self.assertTrue(snd.tocar("fala4"))
        self.assertEqual(snd._pending[0], audio._SEQUENCE)
        snd._native = object()
        self.assertTrue(snd.tocar("fala2"))
        self.assertEqual(snd._pending, (audio._PIP, "oh"))
        self.assertTrue(snd.tocar("diagnostico"))
        self.assertEqual(snd._pending, (audio._TONE, (880, 800)))
        self.assertFalse(snd.tocar("../../other"))
        self.assertFalse(snd.tocar("fala5"))

    def test_stream_stereo16_is_lossless_stereo32_conversion(self):
        snd = fake_audio()
        old_dir = bank.SOUND_DIR
        with tempfile.TemporaryDirectory() as tmp:
            bank.SOUND_DIR = tmp
            sample = bytes((0x11,0x22,0x33,0x44,
                            0x55,0x66,0x77,0x88))
            (pathlib.Path(tmp) / "feliz.raw").write_bytes(sample)
            try:
                # The audio module imported the raw_path function object,
                # which looks up SOUND_DIR in its defining module.
                snd._pending = (audio._RAW, "feliz")
                snd._start(20)
                self.assertEqual(snd._kind, audio._RAW)
                snd._render()
                self.assertEqual(snd._stereo[:16], bytes((
                    0,0,0x11,0x22,0,0,0x33,0x44,
                    0,0,0x55,0x66,0,0,0x77,0x88)))
                self.assertEqual(snd._end, 16)
                self.assertFalse(snd._more)
                self.assertIsNone(snd._sample_file)
            finally:
                bank.SOUND_DIR = old_dir

    def test_missing_pcm_uses_original_multinote_fallback(self):
        snd = fake_audio()
        old_dir = bank.SOUND_DIR
        with tempfile.TemporaryDirectory() as tmp:
            bank.SOUND_DIR = tmp
            try:
                snd._pending = (audio._RAW, "feliz")
                snd._start(20)
                self.assertEqual(snd._kind, audio._SEQUENCE)
                self.assertEqual(snd._sequence, bank.MELODIES["feliz"])
                snd._render()
                self.assertEqual(snd._seq_index, 0)
                self.assertTrue(snd._more)
            finally:
                bank.SOUND_DIR = old_dir

    def test_silent_segments_are_zero_not_dc_offset(self):
        snd = fake_audio()
        snd._pending = (audio._SEQUENCE, ((0, 30),))
        snd._start(20)
        snd._render()
        self.assertEqual(snd._stereo[:snd._end], b"\x00" * snd._end)


class NativePipMenuTests(unittest.TestCase):
    def test_pip_discoverable_and_selectable(self):
        from zoo import registry
        self.assertIn("pip", registry.ELENCO)
        self.assertEqual(registry.NOMES["pip"], "Пип")
        class Frame:
            def fill(self, *args): pass
            def fill_rect(self, *args): pass
            def pixel(self, x, y, color=None):
                return 0 if color is None else None
        class Screen:
            fb = Frame()
            osd_enabled = True
            def mostrar(self): pass
        profile = type("Profile", (), {"tela": Screen()})()
        ui = home.Home(profile)
        ui.page = "pets"
        ui.pet_idx = registry.ELENCO.index("pip")
        self.assertTrue(ui.pip_native_opt_in)
        ui.choose(46, 237)
        self.assertFalse(ui.pip_native_opt_in)
        ui.choose(46, 237)
        self.assertTrue(ui.pip_native_opt_in)
        launches = []
        ui._launch = lambda mode=None: launches.append(ui.selected_pet)
        ui.choose(110, 113)
        self.assertEqual(launches, ["pip"])

    def test_only_native_pip_optin_is_writable_at_launch(self):
        source = (ROOT / "ports" / "es3c28p_launch.py").read_text(encoding="utf-8")
        self.assertIn('game.cfg["personagem"] == "pip"', source)
        self.assertIn('game.cfg["pip_native"] = pip_native', source)
        self.assertIn('game.cfg["hora"] = "real"', source)


if __name__ == "__main__":
    unittest.main()
