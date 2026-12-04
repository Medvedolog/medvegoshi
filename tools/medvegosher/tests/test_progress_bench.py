"""Host-side regression coverage for MedveGosher serial progress and profiling."""
import unittest
from tools.medvegosher import core


class SerialProgressTests(unittest.TestCase):
    def test_manual_baud_and_presets(self):
        for value in ("115200", "921600", "1500000", "2000000", "230400"):
            self.assertEqual(core.parse_baud(value), int(value))
        for value in ("", "auto", "-1", "2500000", "921600.0", "0", "9600x", True):
            with self.assertRaises(ValueError):
                core.parse_baud(value)

    def test_real_esptool_carriage_return_progress(self):
        logs, percentages = [], []
        out = core._Reporter(logs.append, percentages.append)
        out.write("Writing at 0x00001000... (10 %)")
        out.write("\rWriting at 0x00002000... (28.5 %)")
        out.write("\rWriting at 0x00003000... (100 %)")
        self.assertEqual(percentages, [10, 28, 100])

    def test_split_output_and_no_invented_percentage(self):
        seen = []
        out = core._Reporter(lambda line: None, seen.append)
        out.write("Writing at 0x10... (4")
        out.write("5.7 %)\r")
        out.write("Hash of data verified.\n")
        self.assertEqual(seen, [45])
        out.write("Writing at 0x20... (33 %)\r")
        self.assertEqual(seen, [45])  # Updates may not go backwards.
        out.write("Writing at 0x30... (100 %)\r")
        self.assertEqual(seen, [45, 100])

    def test_missing_esptool_stub_fails_closed(self):
        import tempfile
        from pathlib import Path
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            with self.assertRaisesRegex(RuntimeError, "flasher stub JSON"):
                core.verify_esptool_stub_data(root)
            path = root / "1" / "stub_flasher_32s3.json"
            path.parent.mkdir(parents=True)
            path.write_text('{"entry": 4, "text": "YQ=="}', encoding="utf-8")
            self.assertEqual(core.verify_esptool_stub_data(root), path)
            path.write_text('not json', encoding="utf-8")
            with self.assertRaisesRegex(RuntimeError, "Некорректный"):
                core.verify_esptool_stub_data(root)

    def test_native_esptool_progress_hook_restores_logger(self):
        import sys
        import types
        from unittest.mock import patch
        output, progress = [], []
        logger = types.SimpleNamespace(progress_bar=lambda *a, **k: output.append(a))
        original = logger.progress_bar
        fake = types.ModuleType("esptool.logger")
        fake.log = logger
        with patch.dict(sys.modules, {"esptool.logger": fake}):
            with core._esptool_flash_progress(progress.append):
                logger.progress_bar(1, 4, "Writing", "")
                logger.progress_bar(2, 4, "Writing", "")
                logger.progress_bar(2, 4, "Uploading stub", "")
            self.assertIs(logger.progress_bar, original)
        self.assertEqual(progress, [25, 50])
        self.assertEqual(len(output), 3)

    def test_offscreen_benchmark_is_not_mislabeled_pet_fps(self):
        calls = []
        def remote(port, commands):
            calls.append((port, commands))
            return ("MG-BENCH:FREE-BEFORE:12345\n"
                    "MG-BENCH:OFFSCREEN-64-RGB565-FPS:75\n"
                    "MG-PET:UNAVAILABLE:firmware does not publish telemetry\n")
        result = core.pet_performance_diagnostics("COM5", remote_fn=remote)
        self.assertIn("OFFSCREEN-64-RGB565-FPS:75", result)
        self.assertIn("MG-PET:UNAVAILABLE", result)
        self.assertNotIn("MG-PET:FPS:", result)
        self.assertEqual(calls[0][0], "COM5")

    def test_benchmark_rejects_missing_device_output(self):
        with self.assertRaises(RuntimeError):
            core.pet_performance_diagnostics("COM5", remote_fn=lambda *a: "")


if __name__ == "__main__":
    unittest.main()
