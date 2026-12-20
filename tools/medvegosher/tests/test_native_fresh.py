import contextlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch
from zipfile import ZipFile

from tools.medvegosher import native_fresh as n


class SimFlash:
    mac = "0123456789ab"

    def __init__(self):
        self.data = bytearray(b"f" * n.FLASH_BYTES)
        self.writes = []
        self.erased = 0
        self.reboots = 0

    def read(self, offset, length):
        return bytes(self.data[offset:offset + length])

    def erase(self):
        self.erased += 1
        self.data[:] = b"\xff" * len(self.data)

    def write(self, images):
        self.writes.append(tuple(offset for offset, _ in images))
        for offset, body in images:
            self.data[offset:offset + len(body)] = body

    def reboot(self):
        self.reboots += 1


class NativeTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)
        self.zip = self.dir / "test.zip"
        self.backup = self.dir / "backup"
        self.backup.mkdir()
        self.device = SimFlash()
        self.images = tuple((spec[1], bytes([i + 1]) * 4096)
                            for i, spec in enumerate(n.IMAGES))
        fixtures = tuple((*spec[:3], n.digest(data))
                         for spec, (_, data) in zip(n.IMAGES, self.images))
        stack = contextlib.ExitStack()
        self.addCleanup(stack.close)
        stack.enter_context(patch.object(n, "IMAGES", fixtures))
        self.zip_images()

    def zip_images(self, tamper=False):
        with ZipFile(self.zip, "w") as archive:
            for spec, (_, data) in zip(n.IMAGES, self.images):
                archive.writestr(spec[0], data if not tamper else b"wrong")

    def initial(self, allow=True):
        return n.initial_install(self.device, n.load_kit(self.zip), self.backup,
                                 lambda: allow, report=lambda _: None)

    def prepared(self):
        self.device.data[0xF000:0x11000] = n.OTA0_INITIAL
        p = 0x620000 + 8
        self.device.data[p:p + 8] = b"littlefs"

    def test_two_stage_reconnect_reboot_and_only_app_write(self):
        self.initial()
        self.assertEqual(self.device.writes, [(0, 0x8000, 0x20000)])
        self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)
        self.prepared()
        mac = n.load_receipt(self.backup / n.RECEIPT)
        n.finish_install(self.device, n.load_kit(self.zip), mac, report=lambda _: None)
        self.assertEqual(self.device.erased, 1)
        self.assertEqual(self.device.writes[-1], (0x20000,))
        self.assertEqual(self.device.reboots, 2)
        self.assertIn(b"littlefs", self.device.read(0x620000, 8192))
        self.assertEqual(self.device.read(0xF000, 8192), n.OTA0_INITIAL)

    def test_second_read_difference_stops_before_prompt_and_erase(self):
        confirm = Mock(return_value=True)
        self.device.read = Mock(side_effect=[b"x" * n.FLASH_BYTES, b"y" * n.FLASH_BYTES])
        with self.assertRaisesRegex(RuntimeError, "не совпали"):
            n.initial_install(self.device, self.images, self.backup, confirm, report=lambda _: None)
        confirm.assert_not_called()
        self.assertEqual(self.device.erased, 0)

    def test_cancel_keeps_verified_copy_but_never_erases(self):
        with self.assertRaisesRegex(RuntimeError, "Отменено"):
            self.initial(False)
        self.assertEqual(self.device.erased, 0)
        self.assertFalse((self.backup / n.RECEIPT).exists())
        self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)

    def test_tampered_zip_and_receipt_fail_closed(self):
        self.initial()
        (self.backup / n.BACKUP).write_bytes(b"short")
        with self.assertRaises(ValueError):
            n.load_receipt(self.backup / n.RECEIPT)
        self.zip_images(tamper=True)
        with self.assertRaisesRegex(ValueError, "SHA256"):
            n.load_kit(self.zip)

    def test_stage_two_refuses_changed_device_table_ota_app_or_littlefs(self):
        self.initial()
        mac = n.load_receipt(self.backup / n.RECEIPT)
        self.prepared()
        with self.assertRaisesRegex(RuntimeError, "MAC"):
            n.finish_install(self.device, self.images, "101010101010")
        for offset in (0x0, 0x8000, 0x20000, 0xF000, 0x10000, 0x620008):
            with self.subTest(offset=hex(offset)):
                previous = self.device.data[offset]
                self.device.data[offset] ^= 0x44
                with self.assertRaises(RuntimeError):
                    n.finish_install(self.device, self.images, mac)
                self.device.data[offset] = previous
        self.assertEqual(len(self.device.writes), 1)
        self.assertEqual(self.device.erased, 1)

    def test_corrupted_stage1_write_has_no_completion_receipt(self):
        self.device.write = lambda *_: None
        with self.assertRaisesRegex(RuntimeError, "Контрольное чтение"):
            self.initial()
        self.assertFalse((self.backup / n.RECEIPT).exists())
        self.assertTrue((self.backup / n.BACKUP).is_file())

    def test_rejects_nonempty_backup_directory(self):
        (self.backup / "existing.bin").write_bytes(b"sentinel")
        with self.assertRaisesRegex(ValueError, "пустую"):
            self.initial()
        self.assertEqual(self.device.erased, 0)


class NativeTransportTests(unittest.TestCase):
    def test_connected_chip_security_and_exact_flash_before_session(self):
        from esptool import cmds
        for wrong in ("chip", "secure", "encryption", "size", ""):
            with self.subTest(wrong=wrong):
                rom = Mock(CHIP_NAME="ESP32-C3" if wrong == "chip" else "ESP32-S3",
                           secure_download_mode=False)
                rom.get_security_info.return_value = {
                    "parsed_flags": {"SECURE_BOOT_EN": wrong == "secure"},
                    "flash_crypt_cnt": int(wrong == "encryption")}
                rom.read_mac.return_value = (1, 35, 69, 103, 137, 171)
                with patch.object(cmds, "detect_chip", return_value=rom), \
                     patch.object(cmds, "run_stub") as stub, \
                     patch.object(cmds, "attach_flash"), \
                     patch.object(cmds, "detect_flash_size", return_value="8MB" if wrong == "size" else "16MB"):
                    if wrong:
                        with self.assertRaises(RuntimeError), n.connect("COM7", 115200, print):
                            self.fail("Unexpected allowed command session")
                        if wrong != "size":
                            stub.assert_not_called()
                    else:
                        with n.connect("COM7", 115200, lambda _: None) as device:
                            self.assertEqual(device.mac, "0123456789ab")
                    rom._port.close.assert_called_once()



class NativeTransferProgressTests(unittest.TestCase):
    def test_forwards_real_byte_deltas_and_restores_logger_on_failure(self):
        logger = Mock()
        sink = Mock()
        logger.progress = Mock(side_effect=lambda *a, **kw: contextlib.nullcontext(sink))
        original = logger.progress
        seen = []
        with self.assertRaisesRegex(OSError, "disconnect"):
            with n._transfer_progress(logger, lambda i, pct: seen.append((i, pct))):
                with logger.progress(total=100, disable=False, unit="B") as progress:
                    progress.update(advance=20)
                    progress.update(advance=0)
                    progress.update(advance=80)
                with logger.progress(total=50, disable=False) as progress:
                    progress.update(advance=15)
                    raise OSError("disconnect")
        self.assertIs(logger.progress, original)
        self.assertEqual(seen, [(1, 0), (1, 20), (1, 100), (2, 0), (2, 30)])
        self.assertTrue(all(c.kwargs["disable"] for c in original.call_args_list))



    def test_esptool_57_read_reports_real_progress(self):
        try:
            from esptool import cmds
        except ImportError:
            self.skipTest("esptool is not installed")
        if not hasattr(cmds.log, "progress"):
            self.skipTest("requires esptool progress context")
        esp = Mock()

        def simulate_read(address, size, callback):
            callback(size // 2, size, address)
            callback(size, size, address)
            return bytes(size)

        esp.read_flash.side_effect = simulate_read
        events = []
        with patch.object(cmds, "_set_flash_parameters"):
            session = n.Session(cmds, esp, "0123456789ab",
                                transfer=lambda *event: events.append(event))
            self.assertEqual(session.read(0, 256), bytes(256))
        self.assertEqual(events, [("read", 1, 1, 0), ("read", 1, 1, 50),
                                  ("read", 1, 1, 100)])
