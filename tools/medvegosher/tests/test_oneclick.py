import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock

from tools.medvegosher import native_fresh as n, oneclick
from test_native_fresh import SimFlash


class OneClickTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.backup = self.root / "backup"
        self.backup.mkdir()
        self.firmware = self.root / "firmware"
        self.firmware.mkdir()
        self.device = SimFlash()
        sums = {}
        for i, (name, _, _) in enumerate(oneclick.PARTS):
            data = bytes([i + 1]) * 4096
            (self.firmware / name).write_bytes(data)
            sums[name] = n.digest(data)
        (self.firmware / "oneclick.json").write_text(json.dumps({
            "profile": "native-oneclick-16m", "board": "lcdwiki-es3c28p",
            "commit": "ab" * 20, "sha256": sums,
        }), encoding="utf-8")
        self.confirm = Mock(return_value=True)
        self.logs = []

    def install(self):
        oneclick.install(self.device, self.firmware, self.backup,
                         self.confirm, self.logs.append)

    def test_one_erase_one_write_one_reboot_without_second_stage(self):
        original = self.device.read(0, n.FLASH_BYTES)
        self.install()
        self.assertEqual((self.backup / n.BACKUP).read_bytes(), original)
        self.assertEqual(self.device.writes, [(0, 0x8000, 0x20000)])
        self.assertEqual((self.device.erased, self.device.reboots), (1, 1))
        self.assertEqual(self.device.read(0x620000, 4096), b"\xff" * 4096)
        self.assertFalse((self.backup / n.RECEIPT).exists())
        self.confirm.assert_called_once()

    def test_refused_consent_keeps_the_backup_and_does_not_erase(self):
        self.confirm.return_value = False
        with self.assertRaisesRegex(RuntimeError, "Отменено"):
            self.install()
        self.assertEqual(self.device.erased, 0)
        self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)

    def test_wrong_payload_is_rejected_before_backup_and_consent(self):
        (self.firmware / "medvegoshi_native.bin").write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "повреждён"):
            self.install()
        self.confirm.assert_not_called()
        self.assertEqual(self.device.erased, 0)
        self.assertEqual(list(self.backup.iterdir()), [])

    def test_mismatch_on_write_never_reboots_and_keeps_backup(self):
        self.device.write = lambda *_: None
        with self.assertRaisesRegex(RuntimeError, "Контрольное чтение"):
            self.install()
        self.assertEqual(self.device.reboots, 0)
        self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)
