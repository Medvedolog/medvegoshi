"""AMOLED V2 requires the exact kit and explicit consent before erase."""
import json
import unittest
from unittest.mock import Mock, call, patch

from tools.medvegosher import native_fresh as n, native_v1 as v1, native_v2 as v2, profiles
from tools.medvegosher.tests import test_native_v1 as fixtures


def v2_files():
    files = fixtures.kit_files()
    files["BUILD-CONFIG.txt"] = files["BUILD-CONFIG.txt"].replace(
        b"CONFIG_MEDVE_NATIVE_AMOLED_V1=y\n",
        b"CONFIG_MEDVE_NATIVE_AMOLED=y\nCONFIG_MEDVE_NATIVE_AMOLED_V2=y\n",
    )
    files["waveshare-apache-2.0.txt"] = b"Apache 2.0 fixture"
    return files


class V2Tests(unittest.TestCase):
    setUp = fixtures.V1Tests.setUp
    archive_with = fixtures.V1Tests.archive_with

    def test_exact_board_has_full_game_audio_and_wifi(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        self.assertEqual(kit.revision, "V2")
        self.assertEqual(kit.commit, fixtures.SHA)
        self.assertTrue(kit.audio and kit.wifi)
        p = profiles.get_profile(v2.BOARD)
        self.assertEqual(p.flash_bytes, n.FLASH_BYTES)
        self.assertFalse(p.flash_enabled)  # never the legacy flash path
        with self.assertRaises(ValueError):
            v1.load_bundled(self.root)

    def test_wrong_v1_or_partial_v2_rejected_even_with_recomputed_hash(self):
        self.archive_with()
        with self.assertRaises(ValueError):
            v2.load_bundled(self.root)
        for flag in (b"PIP_AUDIO", b"ZOO_COMPANION", b"AMOLED_V1_WIFI", b"FRESH_PROVISIONING"):
            with self.subTest(flag=flag):
                files = v2_files()
                files["BUILD-CONFIG.txt"] = files["BUILD-CONFIG.txt"].replace(
                    b"CONFIG_MEDVE_NATIVE_" + flag + b"=y", b"# disabled")
                self.archive_with(files)
                with self.assertRaises(ValueError):
                    v2.load_bundled(self.root)
        for flag in (b"AMOLED_V1", b"MIC_LAB", b"SNN_LAB", b"FRESH_AUTO_BLANK"):
            with self.subTest(forbidden=flag):
                files = v2_files()
                files["BUILD-CONFIG.txt"] += b"CONFIG_MEDVE_NATIVE_" + flag + b"=y\n"
                self.archive_with(files)
                with self.assertRaises(ValueError):
                    v2.load_bundled(self.root)

    def test_v1_object_cannot_reach_v2_device_access(self):
        self.archive_with()
        wrong = v1.load_bundled(self.root)
        device = Mock()
        with self.assertRaises(ValueError):
            v2.install(device, wrong, self.backup, lambda: True, lambda _: None)
        self.assertEqual(device.mock_calls, [])

    def test_cancel_after_backup_never_erases(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        erase, write, reboot = Mock(), Mock(), Mock()
        self.device.erase, self.device.write, self.device.reboot = erase, write, reboot
        with self.assertRaisesRegex(RuntimeError, "Отменено"):
            v2.install(self.device, kit, self.backup, lambda: False, lambda _: None)
        self.assertEqual((self.backup / n.BACKUP).stat().st_size, n.FLASH_BYTES)
        for method in (erase, write, reboot):
            method.assert_not_called()

    def test_full_install_writes_v2_receipt(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        stages = []
        v2.install(self.device, kit, self.backup, lambda: True, lambda _: None,
                   stage=stages.append)
        self.assertEqual(stages, [
            "Резервная копия: чтение 1 из 2 (16 МиБ)",
            "Сохранение резервной копии на диск",
            "Резервная копия: чтение 2 из 2 (16 МиБ)",
            "Бэкап проверен. Ожидаю подтверждения стирания",
            "Стирание Flash",
            "Запись прошивки",
            *(f"Контрольное чтение: блок {i}/{len(kit.images)}"
              for i in range(1, len(kit.images) + 1)),
            "Перезагрузка платы",
        ])
        receipt = json.loads((self.backup / v1.BACKUP_RECEIPT).read_text(encoding="utf-8"))
        self.assertEqual(receipt["board_profile"], v2.BOARD)
        self.assertEqual(receipt["target_commit"], kit.commit)
        self.assertEqual(receipt["sha256"], n.digest((self.backup / n.BACKUP).read_bytes()))

    def test_skip_backup_requires_consent_before_any_flash_access(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        device = Mock()
        confirm = Mock(return_value=False)
        with self.assertRaisesRegex(RuntimeError, "Отменено"):
            v2.install(device, kit, None, confirm, lambda _: None, skip_backup=True)
        confirm.assert_called_once_with()
        self.assertEqual(device.mock_calls, [])

    def test_skip_backup_writes_and_verifies_without_any_full_dump(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        device = Mock()
        device.read.side_effect = [data for _, data in kit.images]
        before = set(self.root.iterdir())
        with self.subTest("confirmation precedes erase"):
            def confirm():
                self.assertEqual(device.mock_calls, [])
                return True
            v2.install(device, kit, None, confirm, lambda _: None, skip_backup=True)
        self.assertEqual(device.mock_calls, [
            call.erase(), call.write(kit.images),
            *(call.read(offset, len(data)) for offset, data in kit.images), call.reboot(),
        ])
        self.assertEqual(set(self.root.iterdir()), before)
        self.assertEqual(list(self.backup.iterdir()), [])

    def test_skip_backup_never_reboots_after_failed_readback(self):
        self.archive_with(v2_files())
        kit = v2.load_bundled(self.root)
        device = Mock()
        device.read.return_value = b"wrong bytes"
        with self.assertRaisesRegex(RuntimeError, "Контрольное чтение"):
            v2.install(device, kit, None, lambda: True, lambda _: None, skip_backup=True)
        device.erase.assert_called_once_with()
        device.reboot.assert_not_called()

    def test_skip_backup_cannot_be_used_for_v1_or_with_backup_path(self):
        self.archive_with()
        kit = v1.load_bundled(self.root)
        device, confirm = Mock(), Mock(return_value=True)
        with self.assertRaises(ValueError):
            v1.install(device, kit, None, confirm, lambda _: None, skip_backup=True)
        self.archive_with(v2_files())
        with self.assertRaises(ValueError):
            v2.install(device, v2.load_bundled(self.root), self.backup, confirm,
                       lambda _: None, skip_backup=True)
        confirm.assert_not_called()
        self.assertEqual(device.mock_calls, [])

    def test_gui_skip_never_opens_backup_folder_and_is_one_shot(self):
        from tools.medvegosher import gui

        window = Mock()
        window.working = False
        window.monitor_stop = None
        window._is_v2_bundle.return_value = True
        window.v2_available = True
        window.port.get.return_value = "COM5"
        window._baud.return_value = 460800
        window.v2_skip_backup.get.return_value = True
        window._prompt_device.return_value = "COM5"
        with patch.object(gui.simpledialog, "askstring", return_value="V2"), \
                patch.object(gui.filedialog, "askdirectory") as choose_folder, \
                patch.object(gui.native_v2, "load_bundled") as load_kit, \
                patch.object(gui.native_fresh, "connect") as connect, \
                patch.object(gui.native_v2, "install") as install:
            gui.Flasher._install_v2(window)
            window.v2_skip_backup.set.assert_called_once_with(False)
            choose_folder.assert_not_called()
            window._start.call_args.args[1]()
            args, kwargs = install.call_args
            self.assertIs(args[0], connect.return_value.__enter__.return_value)
            self.assertIs(args[1], load_kit.return_value)
            self.assertIsNone(args[2])
            self.assertIs(kwargs["skip_backup"], True)
            self.assertTrue(args[3]())
            self.assertTrue(window._prompt_device.call_args.kwargs["default_cancel"])
