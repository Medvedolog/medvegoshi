import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import Mock
from zipfile import ZipFile

from tools.medvegosher import native_fresh as n, native_v1 as v1, profiles
from tools.medvegosher.tests.test_native_fresh import SimFlash


SHA = "a" * 40


def partition_table():
    records = [
        b"\xaa\x50" + struct.pack("<BBII16sI", kind, subtype, offset, size, name.encode(), 0)
        for name, kind, subtype, offset, size in v1.FRESH_EXPECTED
    ]
    return b"".join(records) + b"\xff" * 32


def kit_files():
    header = bytearray(48)
    header[:4] = b"\xe9\x01\x02\x4f"
    header[12] = 9
    return {
        "bootloader/bootloader.bin": bytes(header),
        "partition_table/partition-table.bin": partition_table(),
        "ota_data_initial.bin": b"\xff" * 0x2000,
        "medvegoshi_native.bin": bytes(header) + b"stub",
        "flash_args": b"--flash_mode dio --flash_freq 80m --flash_size 16MB\n" + b"".join(
            f"{addr:#x} {name}\n".encode() for name, addr, _ in v1.PARTS),
        "BUILD-CONFIG.txt": b'CONFIG_ESPTOOLPY_FLASHSIZE="16MB"\n'
        b"CONFIG_MEDVE_NATIVE_AMOLED_V1=y\nCONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM=y\n"
        b"CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=y\nCONFIG_MEDVE_NATIVE_ZOO_COMPANION=y\n"
        b"CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI=y\nCONFIG_MEDVE_NATIVE_PIP_AUDIO=y\n",
        "READ-ME-FIRST.md": b"test",
        "LICENSES.txt": b"test notices",
        "SOURCE-COMMIT.txt": SHA.encode() + b"\n",
    }


class V1Tests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.archive = self.root / v1.ARCHIVE
        self.backup = self.root / "backup"
        self.backup.mkdir()
        self.device = SimFlash()

    def archive_with(self, files=None, sums=None):
        files = kit_files() if files is None else files
        if sums is None:
            sums = "".join(f"{n.digest(blob)}  {name}\n" for name, blob in files.items()).encode()
        with ZipFile(self.archive, "w") as archive:
            for name, blob in files.items():
                archive.writestr(name, blob)
            archive.writestr("SHA256SUMS", sums)
        expected = n.digest(self.archive.read_bytes())
        (self.root / v1.PIN).write_text(expected + "\n", encoding="ascii")
        return expected

    def test_exact_profile_and_opt_in_features(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)
        self.assertEqual(kit.commit, SHA)
        self.assertTrue(kit.audio and kit.wifi)
        self.assertEqual(tuple(addr for addr, _ in kit.images), (0, 0x8000, 0xf000, 0x20000))
        profile = profiles.get_profile(v1.BOARD)
        self.assertEqual(profile.flash_bytes, 16 * 1024 * 1024)
        self.assertFalse(profile.flash_enabled)  # Legacy MicroPython path may not use it.
        self.assertFalse(profile.wifi_supported)

    def test_zip_self_hashes_are_not_a_trust_anchor(self):
        expected = self.archive_with()
        files = kit_files()
        files["READ-ME-FIRST.md"] += b"modified"
        self.archive_with(files)
        (self.root / v1.PIN).write_text(expected, encoding="ascii")
        with self.assertRaisesRegex(ValueError, "SHA256 ZIP"):
            v1.load_bundled(self.root)
        (self.root / v1.PIN).unlink()
        with self.assertRaises(FileNotFoundError):
            v1.load_bundled(self.root)

    def test_fail_closed_even_with_matching_archive_hash(self):
        for name, value in (
            ("flash_args", kit_files()["flash_args"].replace(b"0x20000", b"0x10000")),
            ("BUILD-CONFIG.txt", kit_files()["BUILD-CONFIG.txt"].replace(b"AMOLED_V1=y", b"AMOLED_V2=y")),
            ("BUILD-CONFIG.txt", kit_files()["BUILD-CONFIG.txt"] + b"CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK=y\n"),
            ("partition_table/partition-table.bin", partition_table().replace(b"ota_0", b"ota_2")),
            ("ota_data_initial.bin", b"\x00" * 0x2000),
            ("medvegoshi_native.bin", b"bad"),
            ("../medvegoshi_native.bin", b"unsafe"),
        ):
            with self.subTest(name=name, length=len(value)):
                files = kit_files()
                files[name] = value
                self.archive_with(files)
                with self.assertRaises(ValueError):
                    v1.load_bundled(self.root)
        self.archive_with(sums=b"irrelevant\n")
        with self.assertRaisesRegex(ValueError, "список SHA256"):
            v1.load_bundled(self.root)

    def test_expected_source_commit_is_required_when_passed(self):
        digest = self.archive_with()
        with self.assertRaisesRegex(ValueError, "исходный коммит"):
            v1._parse_kit(self.archive.read_bytes(), digest, "b" * 40)

    def test_validated_backup_precedes_erase_and_readback(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)

        def confirm():
            self.assertEqual(self.device.erased, 0)
            self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)
            return True

        v1.install(self.device, kit, self.backup, confirm, lambda _: None)
        self.assertEqual(self.device.writes, [(0, 0x8000, 0xf000, 0x20000)])
        self.assertEqual(self.device.erased, 1)
        self.assertEqual(self.device.reboots, 1)
        self.assertEqual(self.device.read(0x620000, 8192), b"\xff" * 8192)

    def test_interruption_preserves_only_original_backup_provenance(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)

        def interrupted(_):
            self.assertEqual(self.device.erased, 1)
            receipt = json.loads((self.backup / v1.BACKUP_RECEIPT).read_text())
            self.assertEqual(receipt["board_profile"], v1.BOARD)
            self.assertEqual(receipt["target_commit"], SHA)
            self.assertEqual(receipt["backup"], n.BACKUP)
            original = (self.backup / n.BACKUP).read_bytes()
            self.assertEqual(receipt["flash_bytes"], len(original))
            self.assertEqual(receipt["sha256"], n.digest(original))
            self.assertEqual(len(receipt["same_board_id_sha256"]), 64)
            self.assertNotIn(self.device.mac, json.dumps(receipt))
            raise OSError("USB disconnected")

        self.device.write = interrupted
        with self.assertRaisesRegex(OSError, "USB disconnected"):
            v1.install(self.device, kit, self.backup, lambda: True, lambda _: None)
        self.assertEqual(self.device.reboots, 0)

    def test_cannot_save_receipt_means_no_erase(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)
        def confirm():
            (self.backup / v1.BACKUP_RECEIPT).mkdir()
            return True

        # Opening a directory for writing raises different OSError subclasses
        # on Windows and POSIX. Either must stop the installer before erase.
        with self.assertRaises(OSError):
            v1.install(self.device, kit, self.backup, confirm, lambda _: None)
        self.assertEqual(self.device.erased, 0)

    def test_abort_mismatching_backup_and_cancel(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)
        confirm = Mock(return_value=True)
        self.device.read = Mock(side_effect=[b"x" * n.FLASH_BYTES, b"y" * n.FLASH_BYTES])
        with self.assertRaisesRegex(RuntimeError, "не совпали"):
            v1.install(self.device, kit, self.backup, confirm, lambda _: None)
        confirm.assert_not_called()
        self.assertEqual(self.device.erased, 0)
        (self.backup / n.BACKUP).unlink()
        self.device = SimFlash()
        with self.assertRaisesRegex(RuntimeError, "Отменено"):
            v1.install(self.device, kit, self.backup, lambda: False, lambda _: None)
        self.assertTrue((self.backup / n.BACKUP).is_file())
        self.assertEqual(self.device.erased, 0)
        self.assertEqual(self.device.writes, [])

    def test_abort_readback_mismatch_before_reboot(self):
        self.archive_with()
        self.device.write = lambda *_: None
        with self.assertRaisesRegex(RuntimeError, "Контрольное чтение"):
            v1.install(self.device, v1.load_bundled(self.root), self.backup,
                       lambda: True, lambda _: None)
        self.assertTrue((self.backup / n.BACKUP).is_file())
        self.assertEqual(self.device.reboots, 0)
