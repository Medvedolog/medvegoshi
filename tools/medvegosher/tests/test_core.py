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
            "application_source_sha": "a" * 40,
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
                                        str((self.root / core.FACTORY).resolve())])
        self.assertIn("921600", seen[0])
        with self.assertRaises(ValueError):
            core.flash("tcp://host:23", self.root / core.FACTORY, esptool_module=Stub())

    def test_target_profiles_first_and_generic_locked(self):
        target = profiles.TARGET_PROFILES
        self.assertEqual(tuple(p.id for p in target),
                         ("lcdwiki-es3c28p", "waveshare-lcd-183",
                          "waveshare-amoled-18-v1", "waveshare-amoled-18-v2"))
        self.assertTrue(target[0].flash_enabled)
        self.assertFalse(target[1].flash_enabled)
        self.assertFalse(target[2].flash_enabled)
        self.assertFalse(target[3].flash_enabled)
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
        result = core.backup("COM3", out, report=lambda msg: None,
                             remote_fn=simulate_remote)
        self.assertEqual(set(result), set(files))
        self.assertEqual((out / "wifi.json").read_bytes(), files["wifi.json"])
        sent = []
        core.restore("COM3", out, report=lambda msg: None,
                     remote_fn=lambda port, args: sent.append(args) or "")
        self.assertEqual(len(sent), 2)
        self.assertTrue(all(call[0:2] == ["fs", "cp"] for call in sent))



class ExternalFirmwareTests(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.addCleanup(self.t.cleanup)
        self.root = Path(self.t.name)
        self.image = self.root / "some-vendor-firmware-2023.bin"
        self.image.write_bytes(b"\xe9" + bytes(range(1, 24)) + b"\x00" * 8000)

    def test_select_unbundled_old_version_from_any_folder(self):
        img = core.inspect_external_bin(self.image, "0x0", 4 * 1024 * 1024)
        self.assertEqual(img.path, self.image.resolve())
        self.assertEqual(img.size, self.image.stat().st_size)
        self.assertTrue(img.starts_with_esp_header)
        self.assertEqual(img.sha256, sha(self.image))
        self.assertEqual(img.offset, 0)
        self.assertEqual(core.parse_flash_offset("0x10000"), 65536)
        self.assertEqual(core.parse_flash_offset("4096"), 4096)

    def test_list_bin_in_exe_folder_and_firmware_subfolder(self):
        child = self.root / "firmware"
        child.mkdir()
        (child / "old.bin").write_bytes(b"old")
        (child / "skip.zip").write_bytes(b"zip")
        found = core.local_firmware_bins(self.root)
        self.assertEqual(set(found), {str(self.image.resolve()), str((child / "old.bin").resolve())})

    def test_wrong_address_size_or_extension_refused(self):
        for offset in ("-1", "0x1001", "one", "", "-0x1000"):
            with self.subTest(offset=offset):
                with self.assertRaises(ValueError):
                    core.inspect_external_bin(self.image, offset)
        with self.assertRaises(core.BundleError):
            core.inspect_external_bin(self.image, 0x10000, 0x11000)
        with self.assertRaises(core.BundleError):
            core.inspect_external_bin(self.root / "nonexistent.bin", "0x0")
        with self.assertRaises(core.BundleError):
            core.inspect_external_bin(self.image.with_suffix(".zip"), "0x0")

    class FlashSession:
        def __init__(self, chip="ESP32-C3", size="4MB"):
            self.CHIP_NAME = chip
            self.size = size
            self._port = self
            self.calls = []
            self.secure_download_mode = False
            self.secure = False
            self.crypt = 0
            self.IS_STUB = True
            self.corrupt = False
            self.security_error = False

        def detect_chip(self, port):
            self.calls.append(("open", port))
            return self

        def get_security_info(self):
            if self.security_error:
                raise RuntimeError("no response")
            return {"parsed_flags": {"SECURE_BOOT_EN": self.secure},
                    "flash_crypt_cnt": self.crypt}

        def run_stub(self, rom):
            assert rom is self
            self.calls.append(("stub",))
            return self

        def attach_flash(self, esp):
            assert esp is self

        def detect_flash_size(self, esp):
            assert esp is self
            return self.size

        def change_baud(self, baud):
            self.calls.append(("baud", baud))

        def write_flash(self, esp, images):
            assert esp is self
            ((address, self.data),) = images
            self.calls.append(("write", address))

        def read_flash(self, esp, offset, length, *, no_progress):
            assert esp is self
            self.calls.append(("read", offset, length))
            return bytes(length) if self.corrupt else self.data

        def hard_reset(self):
            self.calls.append(("reboot",))

        def close(self):
            self.calls.append(("close",))

    def test_foreign_bin_single_session_readback_before_reboot(self):
        session = self.FlashSession()
        result = core.flash_external(
            "COM15", self.image, "0x10000", cmds_module=session,
            profile="esp32c3-generic", acknowledged=True)
        self.assertEqual(result.offset, 0x10000)
        self.assertEqual(session.data, self.image.read_bytes())
        self.assertEqual(session.calls, [
            ("open", "COM15"), ("stub",), ("baud", core.SPEED),
            ("write", 0x10000), ("read", 0x10000, result.size),
            ("reboot",), ("close",)])

    def test_external_flash_refuses_consent_chip_bounds_and_bad_security(self):
        session = self.FlashSession()
        with self.assertRaises(PermissionError):
            core.flash_external("COM6", self.image, cmds_module=session,
                                profile="esp32c3-generic")
        self.assertEqual(session.calls, [])
        for profile, options, offset, error in (
                ("lcdwiki-es3c28p", {}, "0x0", RuntimeError),
                ("esp32c3-generic", {}, "0x400000", core.BundleError),
                ("esp32c3-generic", {"secure": True}, "0x0", RuntimeError),
                ("esp32c3-generic", {"crypt": 7}, "0x0", RuntimeError),
                ("esp32c3-generic", {"secure_download_mode": True}, "0x0", RuntimeError),
                ("esp32c3-generic", {"security_error": True}, "0x0", RuntimeError),
                ("esp32c3-generic", {"IS_STUB": False}, "0x0", RuntimeError),
                ("esp32c3-generic", {"size": None}, "0x0", RuntimeError)):
            with self.subTest(profile=profile, options=options, offset=offset):
                session = self.FlashSession()
                for key, value in options.items():
                    setattr(session, key, value)
                with self.assertRaises(error):
                    core.flash_external("COM6", self.image, offset, cmds_module=session,
                                        profile=profile, acknowledged=True)
                self.assertNotIn("write", [op[0] for op in session.calls])
                self.assertEqual(session.calls[-1], ("close",))

    def test_external_flash_requires_exact_known_capacity(self):
        for size in ("8MB", "16MB"):
            with self.subTest(size=size):
                session = self.FlashSession(chip="ESP32-S3", size=size)
                options = dict(cmds_module=session, profile="waveshare-amoled-18-v1",
                               acknowledged=True)
                if size == "8MB":
                    with self.assertRaisesRegex(RuntimeError, "Объём Flash"):
                        core.flash_external("COM4", self.image, **options)
                    self.assertNotIn(("write", 0), session.calls)
                else:
                    core.flash_external("COM4", self.image, **options)
                    self.assertIn(("write", 0), session.calls)

    def test_external_flash_rejects_replaced_bin_after_approval(self):
        expected = core.inspect_external_bin(self.image)
        self.image.write_bytes(b"\xe9" + bytes(expected.size - 1))
        session = self.FlashSession()
        with self.assertRaisesRegex(RuntimeError, "после подтверждения"):
            core.flash_external("COM4", self.image, cmds_module=session,
                                profile="esp32c3-generic", acknowledged=True,
                                expected_image=expected)
        self.assertEqual(session.calls, [])

    def test_external_flash_readback_error_no_reboot(self):
        session = self.FlashSession()
        session.corrupt = True
        with self.assertRaisesRegex(RuntimeError, "Контрольное чтение"):
            core.flash_external("COM4", self.image, cmds_module=session,
                                profile="esp32c3-generic", acknowledged=True)
        self.assertIn(("write", 0), session.calls)
        self.assertNotIn(("reboot",), session.calls)
        self.assertEqual(session.calls[-1], ("close",))



class ExistingFirmwareKitTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.standalone = self.root / "exe"
        self.standalone.mkdir()
        (self.standalone / "MedveGosher.exe").write_bytes(b"sample-exe")
        (self.standalone / "bjorni.ico").write_bytes(b"sample-icon")

    def test_partial_kit_marks_firmware_missing(self):
        from tools.medvegosher import assemble_kit as kit
        path = kit.assemble(self.standalone, self.root / "release")
        self.assertTrue(path.is_file())
        with zipfile.ZipFile(path) as archive:
            files = set(archive.namelist())
            self.assertIn("MedveGosher/MedveGosher.exe", files)
            manifest = json.loads(archive.read("MedveGosher/KIT-MANIFEST.json"))
            self.assertFalse(manifest["firmware"]["lcdwiki-es3c28p"]["included"])
            self.assertFalse(manifest["firmware"]["waveshare-amoled-18-v1"]["included"])
        with self.assertRaises(RuntimeError):
            kit.assemble(self.standalone, self.root / "must-fail",
                         require_es3=True)

    def test_complete_es3_kit_keeps_bin_unmodified_next_to_exe(self):
        from tools.medvegosher import assemble_kit as kit
        fw = self.root / "paired"
        fw.mkdir()
        Fixture(fw)
        kit.verify_es3(fw, "a" * 40)
        es3 = {
            "path": fw, "source_sha": "a" * 40, "run_id": 321,
            "artifact_id": 654, "name": kit.ES3_NAME,
        }
        path = kit.assemble(self.standalone, self.root / "release", es3=es3,
                            require_es3=True)
        with zipfile.ZipFile(path) as archive:
            self.assertIn("MedveGosher/" + core.FACTORY, archive.namelist())
            self.assertEqual(hashlib.sha256(
                archive.read("MedveGosher/" + core.FACTORY)).hexdigest(),
                sha(fw / core.FACTORY))
            manifest = json.loads(archive.read("MedveGosher/KIT-MANIFEST.json"))
            entry = manifest["firmware"]["lcdwiki-es3c28p"]
            self.assertEqual((entry["workflow_run_id"], entry["source_sha"]),
                             (321, "a" * 40))
        self.assertTrue((self.root / "release" / (kit.PACKAGE + ".sha256")).is_file())

    def test_existing_artifact_selection_filters_foreign_and_expired(self):
        from tools.medvegosher import assemble_kit as kit
        class Resolver(kit.ArtifactResolver):
            def _api(self, path):
                if "artifacts?" in path:
                    return {"artifacts": [
                        {"id": 1, "name": kit.ES3_NAME, "created_at": "2026-01-03",
                         "expired": True,
                         "workflow_run": {"id": 10, "head_branch": "feature/russian-game-ui"}},
                        {"id": 2, "name": kit.ES3_NAME, "created_at": "2026-01-02",
                         "expired": False,
                         "workflow_run": {"id": 20, "head_branch": "other"}},
                        {"id": 3, "name": kit.ES3_NAME, "created_at": "2026-01-01",
                         "expired": False,
                         "workflow_run": {"id": 30, "head_branch": "feature/russian-game-ui"}},
                    ]}
                return {"jobs": [{"name": kit.ES3_JOB, "conclusion": "success"}]}
        resolver = Resolver("org/repo", "fake-token", "feature/russian-game-ui")
        self.assertEqual([x["id"] for x in resolver.candidates(kit.ES3_NAME)], [3])
        self.assertEqual([x["id"] for x in resolver.candidates(kit.ES3_NAME, pinned="30")], [3])
        self.assertEqual(resolver.candidates(kit.ES3_NAME, pinned="10"), [])
        self.assertTrue(resolver.verified_firmware_job(30, kit.ES3_JOB))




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



class FailureRecoveryTests(unittest.TestCase):
    """Fail-closed host scenarios; no ESP32 connected to CI."""
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        Fixture(self.root)
        self.detect = lambda port: core.ProbeResult(
            "esp32s3", core.FLASH_BYTES, "fixture")

    def test_com_port_busy_does_not_claim_flash_success(self):
        class BusyPort:
            def main(self, args):
                raise PermissionError("COM7: Access is denied (in use)")
        reports = []
        with self.assertRaises(PermissionError):
            core.flash("COM7", self.root / core.FACTORY,
                       report=reports.append, esptool_module=BusyPort(),
                       probe_fn=self.detect)
        self.assertFalse(any("Прошивка записана" in item for item in reports))

    def test_usb_disconnect_aborts_write_no_false_100_percent(self):
        class Disconnect:
            def main(self, args):
                print("Writing at 0x00001000... (20 %)", end="\\r")
                raise OSError("USB serial disconnected")
        reports, progress = [], []
        with self.assertRaisesRegex(OSError, "disconnected"):
            core.flash("COM8", self.root / core.FACTORY,
                       report=reports.append, progress=progress.append,
                       esptool_module=Disconnect(), probe_fn=self.detect)
        self.assertNotIn(100, progress)
        self.assertFalse(any("Прошивка записана" in item for item in reports))

    def test_corrupt_bin_is_rejected_before_usb_write(self):
        image = self.root / core.FACTORY
        with image.open("r+b") as output:
            output.seek(100)
            output.write(b"BAD-IMAGE")
        class Stub:
            def main(self, args):
                raise AssertionError("Should never use serial")
        with self.assertRaises(core.BundleError):
            core.flash("COM7", image, esptool_module=Stub(),
                       probe_fn=self.detect)

    def test_failed_upgrade_keeps_backup_on_disk(self):
        original = {"wifi.json": b'{"ssid":"bear"}',
                    "config.json": b'{"pet":"bjorny"}'}
        def remote(port, args):
            if args[0] == "exec":
                return "MG-DATA:wifi.json,config.json"
            if args[:2] == ["fs", "cp"]:
                Path(args[3]).write_bytes(original[args[2][1:]])
                return ""
            raise AssertionError(args)
        backup = self.root / "safe-backup"
        core.backup("COM7", backup, report=lambda msg: None, remote_fn=remote)
        class Disconnect:
            def main(self, args):
                raise ConnectionError("USB cable removed")
        with self.assertRaises(ConnectionError):
            core.flash("COM7", self.root / core.FACTORY,
                       esptool_module=Disconnect(), probe_fn=self.detect)
        for name, content in original.items():
            self.assertEqual((backup / name).read_bytes(), content)
        # A destructive full image write cannot be undone without another flash.


if __name__ == "__main__":
    unittest.main()
