"""Explicit, two-stage clean install for the approved ES3C28P Native kit."""
import contextlib
import hashlib
import json
import os
from pathlib import Path
import re
from zipfile import ZipFile

from tools.medvegosher import core

FLASH_BYTES = 16 * 1024 * 1024
COMMIT = "e4db6a1d0e68b8059d9f7d3f50efe1074e275c74"
# The first approved board-untested kit is pinned deliberately. A new kit
# requires updating the approved payloads, not trusting metadata inside a ZIP.
IMAGES = (
    ("01-clean/bootloader.bin", 0x0, 0x8000,
     "ae23b0762a12c0fc9375c95aad14dc08d69bf1420c3023b899f3754c2f710798"),
    ("01-clean/partition-table.bin", 0x8000, 0x1000,
     "04cf0d0b74e4cb57e5956ec750cfed6cd60c1b772820bb5fb24a05b4e100dabe"),
    ("01-clean/medvegoshi_native.bin", 0x20000, 0x300000,
     "a1c4fc8ebbf5c7055644c4fb55f6814c6b6e83876da7c75422ae4809e19de7db"),
    ("02-zoo/medvegoshi_native.bin", 0x20000, 0x300000,
     "c717742acf1c053e1ce38bb0fc4e27297fb1399659b5aad0f39aaad359a71574"),
)
BACKUP = "original-16MiB.bin"
RECEIPT = "native-stage1.json"
STAGE1 = "ES3C28P-NATIVE-STAGE1"
MAC = re.compile(r"[0-9a-f]{12}")
# ESP-IDF 5.5.2 writes its first valid OTA selection when no factory
# partition exists. seq=1 selects OTA_0; ESP_OTA_IMG_VALID=2; CRC32_LE
# over seq starting with UINT32_MAX is 0x4743989a.
OTA0_INITIAL = (b"\x01\x00\x00\x00" + b"\xff" * 20 +
                b"\x02\x00\x00\x00\x9a\x98\x43\x47" + b"\xff" * (8192 - 32))



def digest(data):
    return hashlib.sha256(data).hexdigest()


def load_kit(path):
    path = Path(path)
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("ZIP слишком большой для утверждённого комплекта Native")
    with ZipFile(path) as archive:
        members = archive.infolist()
        if len(members) > 40 or len({i.filename for i in members}) != len(members):
            raise ValueError("Неоднозначное содержимое ZIP Native")
        out = []
        for name, offset, maximum, expected in IMAGES:
            member = archive.getinfo(name)
            if not 0 < member.file_size <= maximum:
                raise ValueError("Неверный размер: " + name)
            data = archive.read(member)
            if digest(data) != expected:
                raise ValueError("SHA256 не совпадает с утверждённым образом: " + name)
            out.append((offset, data))
    return tuple(out)


@contextlib.contextmanager
def connect(port, baud, report, *, transfer=None):
    from esptool import cmds
    if not isinstance(port, str) or not re.fullmatch(r"COM\d{1,3}", port, re.I):
        raise ValueError("Выберите корректный COM-порт")
    baud = core.parse_baud(baud)
    capture = core._Reporter(report)
    with contextlib.redirect_stdout(capture), contextlib.redirect_stderr(capture):
        rom = cmds.detect_chip(port)
        try:
            if rom.CHIP_NAME != "ESP32-S3" or rom.secure_download_mode:
                raise RuntimeError("Нужен ESP32-S3 в обычном режиме ROM")
            info = rom.get_security_info()
            if info["parsed_flags"]["SECURE_BOOT_EN"] or info["flash_crypt_cnt"].bit_count() % 2:
                raise RuntimeError("Secure Boot / шифрование Flash: запись запрещена")
            mac = bytes(rom.read_mac()).hex()
            if not MAC.fullmatch(mac) or mac in ("0" * 12, "f" * 12):
                raise RuntimeError("Не удалось определить идентификатор платы")
            esp = cmds.run_stub(rom)
            if baud != 115200:
                esp.change_baud(baud)
            cmds.attach_flash(esp)
            if cmds.detect_flash_size(esp) != "16MB":
                raise RuntimeError("Профиль требует Flash 16 МиБ")
            report("ESP32-S3, Flash 16 МиБ, Secure Boot и шифрование отключены.")
            yield Session(cmds, esp, mac, transfer=transfer)
        finally:
            rom._port.close()
            capture.flush()


@contextlib.contextmanager
def _transfer_progress(logger, notify):
    """Forward esptool 5.7's real byte updates without terminal rendering."""
    original = logger.progress
    segment = 0

    @contextlib.contextmanager
    def track(*args, **kwargs):
        nonlocal segment
        total = kwargs.get("total", 0)
        segment += 1
        index = segment
        kwargs["disable"] = True
        with original(*args, **kwargs) as sink:
            class Transfer:
                done = 0
                last = -1

                def update(self, *args, **kwargs):
                    self.done += kwargs.get("advance", 0) or 0
                    if total:
                        percent = max(0, min(100, int(self.done * 100 / total)))
                        if percent != self.last:
                            notify(index, percent)
                            self.last = percent
                    return sink.update(*args, **kwargs)
            if total:
                notify(index, 0)
            yield Transfer()

    logger.progress = track
    try:
        yield
    finally:
        logger.progress = original


class Session:
    def __init__(self, cmds, esp, mac, *, transfer=None):
        self.cmds, self.esp, self.mac = cmds, esp, mac
        self.transfer = transfer

    def _run_transfer(self, category, action, count=1):
        if self.transfer is None:
            return action(True)
        from esptool.logger import log
        with _transfer_progress(log, lambda index, percent:
                self.transfer(category, index, count, percent)):
            return action(False)

    def read(self, offset, length):
        data = self._run_transfer("read", lambda quiet:
            self.cmds.read_flash(self.esp, offset, length, no_progress=quiet))
        if not isinstance(data, bytes) or len(data) != length:
            raise RuntimeError("Неполное чтение Flash")
        return data

    def erase(self):
        self.cmds.erase_flash(self.esp)

    def write(self, images):
        images = list(images)
        self._run_transfer("write", lambda quiet:
            self.cmds.write_flash(self.esp, images, no_progress=quiet), len(images))

    def reboot(self):
        self.esp.hard_reset()


def _validate_images(images):
    if len(images) != len(IMAGES) or any(
        offset != spec[1] or not 0 < len(data) <= spec[2] or digest(data) != spec[3]
        for (offset, data), spec in zip(images, IMAGES)
    ):
        raise ValueError("Допустим только проверенный комплект Native")


def _compare(device, images, *, stage=None):
    for index, (offset, expected) in enumerate(images, 1):
        if stage:
            stage(f"Контрольное чтение: блок {index}/{len(images)}")
        if device.read(offset, len(expected)) != expected:
            raise RuntimeError("Контрольное чтение не совпало по адресу %#x" % offset)


def backup_before_erase(device, destination, confirm_erase, report, *, stage=None):
    """Return the digest only after two matching reads, saved copy and consent."""
    destination = Path(destination)
    if not destination.is_dir() or any(destination.iterdir()):
        raise ValueError("Выберите отдельную пустую папку для резервной копии")
    if not MAC.fullmatch(device.mac):
        raise ValueError("Неизвестный MAC платы")
    report("Читаю первый полный дамп Flash (16 МиБ).")
    if stage:
        stage("Резервная копия: чтение 1 из 2 (16 МиБ)")
    first = device.read(0, FLASH_BYTES)
    if len(first) != FLASH_BYTES:
        raise RuntimeError("Размер первого дампа не 16 МиБ")
    if stage:
        stage("Сохранение резервной копии на диск")
    path = destination / BACKUP
    with path.open("xb") as f:
        f.write(first)
        f.flush()
        os.fsync(f.fileno())
    report("Читаю Flash повторно перед стиранием.")
    if stage:
        stage("Резервная копия: чтение 2 из 2 (16 МиБ)")
    if device.read(0, FLASH_BYTES) != first or path.read_bytes() != first:
        raise RuntimeError("Две копии Flash не совпали. Ничего не стёрто.")
    sha = digest(first)
    report("Бэкап проверен: %s | SHA256 %s" % (path, sha))
    if stage:
        stage("Бэкап проверен. Ожидаю подтверждения стирания")
    if not confirm_erase():
        raise RuntimeError("Отменено: Flash не стёрта, копия сохранена")
    return sha


def initial_install(device, images, destination, confirm_erase, report=print):
    """No mutation before two matching full reads, saved copy and consent."""
    _validate_images(images)
    sha = backup_before_erase(device, destination, confirm_erase, report)
    destination = Path(destination)
    report("Стираю Flash и записываю загрузчик, разметку и стартовое приложение.")
    device.erase()
    device.write(images[:3])
    _compare(device, images[:3])
    with (destination / RECEIPT).open("x", encoding="utf-8") as f:
        json.dump({"stage": STAGE1, "commit": COMMIT, "mac": device.mac, "backup_sha256": sha}, f)
        f.flush()
        os.fsync(f.fileno())
    report("Этап 1 подтверждён чтением. Контрольный файл: %s" % (destination / RECEIPT))
    device.reboot()


def load_receipt(path):
    path = Path(path)
    if path.name != RECEIPT or path.stat().st_size > 1024:
        raise ValueError("Выберите файл " + RECEIPT)
    data = json.loads(path.read_text(encoding="utf-8"))
    backup = path.with_name(BACKUP)
    if (not isinstance(data, dict) or set(data) != {"stage", "commit", "mac", "backup_sha256"}
        or data["stage"] != STAGE1 or data["commit"] != COMMIT
        or not isinstance(data["mac"], str) or not MAC.fullmatch(data["mac"])
        or backup.stat().st_size != FLASH_BYTES or core._sha(backup) != data["backup_sha256"]):
        raise ValueError("Нет проверенного бэкапа или этап 1 другой версии")
    return data["mac"]


def finish_install(device, images, mac, report=print):
    """Only the same board after our factory path, with OTA_0 still selected."""
    _validate_images(images)
    if mac != device.mac:
        raise RuntimeError("Выбрана не та плата: MAC не совпадает с этапом 1")
    _compare(device, images[:3])
    if device.read(0xF000, 0x2000) != OTA0_INITIAL:
        raise RuntimeError("OTA-данные изменились: не могу гарантировать активный OTA_0")
    # This is a superblock signature check, not a filesystem consistency check.
    # User must also confirm the explicit successful mount on the screen.
    if b"littlefs" not in device.read(0x620000, 8192):
        raise RuntimeError("Не найдена сигнатура LittleFS. Сначала подготовьте её на экране платы.")
    report("Разметка и OTA_0 сверены, записываю только приложение со звуком.")
    device.write(images[3:])
    _compare(device, images[3:])
    device.reboot()
