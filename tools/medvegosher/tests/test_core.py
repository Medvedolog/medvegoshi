"""Host-only tests; no serial device, erase or Wi-Fi secrets required."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from tools.medvegosher import core, profiles


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


class Fixture:
    def __init__(self, base):
        self.base = Path(base)
        payload = b"print('hello')\n"
        index = hashlib.sha256(payload).hexdigest() + "  es3_game_app.py\n"
        with zipfile.ZipFile(self.base / core.APP, "w") as archive:
            archive.writestr("es3_game_app.py", payload)
            archive.writestr(core.SUMS, index)
        index_hash = hashlib.sha256(index.encode()).hexdigest()
        fw = b"MPY-HEADER-" + index_hash.encode() + b"-END"
        (self.base / core.NATIVE).write_bytes(fw)
        with (self.base / core.FACTORY).open("wb") as target:
            target.write(fw)
            target.write(b"\xff" * (core.FLASH_BYTES - len(fw)))
        (self.base / core.META).write_text(json.dumps({
            "schema_version": 1,
            "board_id": "ES3C28P",
            "target_chip": "esp32s3",
            "flash_size_bytes": core.FLASH_BYTES,
            "factory_offset": 0,
            "status": "BUILT_NOT_HARDWARE_TESTED",
            "factory_image": core.FACTORY,
            "filesystem": "raw LittleFS2 in vfs partition at 0x200000",
            "application_index_sha256": index_hash,
        }), encoding="utf-8")
        files = [core.APP, core.NATIVE, core.FACTORY, core.META]
        (self.base / core.SUMS).write_text(
            "".join(sha(self.base / name) + "  " + name + "\n" for name in files))


class CoreTests(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.addCleanup(self.t.cleanup)
        self.root = Path(self.t.name)
        Fixture(self.root)

    def test_paired_factory_passes_integrity(self):
        digest = core.Bundle(self.root).verify()
        self.assertRegex(digest, r"^[a-f0-9]{64}$")

    def test_tampered_factory_is_rejected(self):
        path = self.root / core.FACTORY
        with path.open("r+b") as output:
            output.seek(37)
            output.write(b"X")
        with self.assertRaises(core.BundleError):
            core.Bundle(self.root).verify()

    def test_bad_zip_index_is_rejected(self):
        zip_path = self.root / core.APP
        with zipfile.ZipFile(zip_path, "w") as archive:
            archive.writestr("es3_game_app.py", b"altered")
            archive.writestr(core.SUMS, "bad  es3_game_app.py\n")
        lines = (self.root / core.SUMS).read_text().splitlines()
        (self.root / core.SUMS).write_text(
            "\n".join((sha(zip_path) + "  " + core.APP) if line.endswith(core.APP)
                      else line for line in lines) + "\n")
        with self.assertRaises(core.BundleError):
            core.Bundle(self.root).verify()

    def test_esptool_factory_uses_only_esp32s3_and_address_zero(self):
        seen = []
        class Stub:
            def main(self, args):
                seen.append(args)
        messages = []
        core.flash("COM7", self.root / core.FACTORY, messages.append,
                   esptool_module=Stub(),
                   probe_fn=lambda port: core.ProbeResult(
                       "esp32s3", core.FLASH_BYTES, "fixture"))
        self.assertEqual(seen[0][:4], ["--chip", "esp32s3", "--port", "COM7"])
        self.assertEqual(seen[0][-3:], ["write-flash", "0x0",
                                        str(self.root / core.FACTORY)])
        self.assertIn("921600", seen[0])
        with self.assertRaises(ValueError):
            core.flash("tcp://host:23", self.root / core.FACTORY, esptool_module=Stub())

    def test_target_profiles_first_and_generic_locked(self):
        target = profiles.TARGET_PROFILES
        self.assertEqual(tuple(p.id for p in target),
                         ("lcdwiki-es3c28p", "waveshare-lcd-183",
                          "waveshare-amoled-18-v1"))
        self.assertTrue(target[0].flash_enabled)
        self.assertFalse(target[1].flash_enabled)
        self.assertFalse(target[2].flash_enabled)
        self.assertFalse(any(p.flash_enabled for p in profiles.OTHER_PROFILES))
        with self.assertRaises(ValueError):
            core.Bundle(self.root, "waveshare-amoled-18-v1")
        with self.assertRaises(ValueError):
            core.Bundle(self.root, "esp32c3-generic")

    def test_wrong_board_metadata_rejected(self):
        path = self.root / core.META
        metadata = json.loads(path.read_text())
        metadata["board_id"] = "WAVESHARE-AMOLED-V1"
        path.write_text(json.dumps(metadata))
        manifest = self.root / core.SUMS
        manifest.write_text(manifest.read_text().replace(
            next(row for row in manifest.read_text().splitlines()
                 if row.endswith(core.META)).split("  ")[0],
            sha(path)))
        with self.assertRaisesRegex(core.BundleError, "профилю"):
            core.Bundle(self.root).verify()

    def test_auto_detection_of_non_s3_family(self):
        seen = []
        class Stub:
            def main(self, args):
                seen.append(args)
                print("Chip is ESP32-C3 (QFN32)")
                print("Detected flash size: 4 MB")
        result = core.probe("COM12", esptool_module=Stub())
        self.assertEqual((result.chip, result.flash_bytes),
                         ("esp32c3", 4 * 1024 * 1024))
        self.assertEqual(seen[0][:4], ["--chip", "auto", "--port", "COM12"])
        with self.assertRaisesRegex(RuntimeError, "Чип"):
            core.require_compatible_hardware(profiles.DEFAULT_PROFILE, result)

    def test_refuse_write_on_wrong_chip_or_flash_size(self):
        calls = []
        class Stub:
            def main(self, args):
                calls.append(args)
        expected = self.root / core.FACTORY
        for chip, flash in (("esp32c3", core.FLASH_BYTES),
                            ("esp32s3", 4 * 1024 * 1024)):
            with self.assertRaises(RuntimeError):
                core.flash("COM6", expected, esptool_module=Stub(),
                           probe_fn=lambda port: core.ProbeResult(chip, flash, "test"))
        self.assertEqual(calls, [])
        with self.assertRaises(ValueError):
            core.flash("COM6", expected, esptool_module=Stub(),
                       profile="esp32c3-generic")
        self.assertEqual(calls, [])

    def test_unknown_flash_size_blocks_write(self):
        with self.assertRaisesRegex(RuntimeError, "Размер Flash"):
            core.parse_probe_output("Chip is ESP32-S3 (QFN56)\\nManufacturer: c8")
        with self.assertRaises(RuntimeError):
            core.parse_probe_output("Detected flash size: 16 MB")
        result = core.parse_probe_output(
            "Chip is ESP32-S3 (QFN56)\\nDetected flash size: 16 MB")
        self.assertTrue(core.require_compatible_hardware(
            profiles.DEFAULT_PROFILE, result))

    def test_credentials_cannot_inject_device_script(self):
        ssid = "x';print(1)#"
        password = "safePass123"
        code = core.wifi_script(ssid, password)
        self.assertIn("MG-WIFI-SAVED", code)
        self.assertEqual(code.count("print(1)"), 1)
        self.assertIn("json.loads", code)
        with self.assertRaises(ValueError):
            core.wifi_script("wifi", "abc")
        self.assertIn("wifi.json.new", code)

    def test_wifi_confirmation_does_not_log_credentials(self):
        requests = []
        def remote(port, args):
            requests.append((port, args))
            return "MG-WIFI-SAVED\n"
        self.assertTrue(core.configure_wifi("COM4", "PrivateSSID", "SecretPass123",
                                            remote_fn=remote))
        self.assertEqual(requests[0][0], "COM4")
        self.assertEqual(requests[0][1][0], "exec")
        with self.assertRaises(RuntimeError):
            core.configure_wifi("COM4", "PrivateSSID", "SecretPass123",
                                remote_fn=lambda *args: "error")

    def test_backup_restore_allowlist(self):
        files = {"wifi.json": b'{"ssid":"x"}',
                 "config.json": b'{"personagem":"bjorni"}'}
        def simulate_remote(port, args):
            if args[0] == "exec":
                return "MG-DATA:wifi.json,config.json\n"
            if args[:2] == ["fs", "cp"]:
                name = args[2].lstrip(":")
                if name in files:
                    Path(args[3]).write_bytes(files[name])
                return ""
            return ""
        out = self.root / "backup"
        result = core.backup("COM3", out, remote_fn=simulate_remote)
        self.assertEqual(set(result), set(files))
        self.assertEqual((out / "wifi.json").read_bytes(), files["wifi.json"])
        sent = []
        core.restore("COM3", out,
                     remote_fn=lambda port, args: sent.append(args) or "")
        self.assertEqual(len(sent), 2)
        self.assertTrue(all(call[0:2] == ["fs", "cp"] for call in sent))


class IconTests(unittest.TestCase):
    def test_bjorni_icon_is_generated_from_idle_cell(self):
        try:
            from PIL import Image, ImageDraw
            from tools.medvegosher.make_icon import build
        except ImportError:
            self.skipTest("Pillow unavailable")
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            atlas = Image.new("RGBA", (416,336), (0,0,0,0))
            dr = ImageDraw.Draw(atlas)
            dr.ellipse((6,7,48,53), fill=(161,81,47,255))
            source = root / "source.png"
            atlas.save(source)
            out = root / "bjorni.ico"
            build(source, out)
            with Image.open(out) as image:
                self.assertEqual(image.size, (256,256))


if __name__ == "__main__":
    unittest.main()
