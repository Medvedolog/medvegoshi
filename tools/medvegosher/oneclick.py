"""Factory-write only the clean-install game embedded in the dedicated EXE."""
import json
from pathlib import Path
import re

from tools.medvegosher import native_fresh as n

PARTS = (
    ("bootloader.bin", 0x0, 0x8000),
    ("partition-table.bin", 0x8000, 0x1000),
    ("medvegoshi_native.bin", 0x20000, 0x300000),
)


def load_bundled(root):
    root = Path(root)
    manifest = root / "oneclick.json"
    if not 0 < manifest.stat().st_size <= 4096:
        raise ValueError("Неверный манифест установки")
    meta = json.loads(manifest.read_text(encoding="utf-8"))
    if (meta["board"] != "lcdwiki-es3c28p" or meta["profile"] != "native-oneclick-16m"
            or re.fullmatch(r"[a-f0-9]{40}", meta["commit"]) is None
            or set(meta["sha256"]) != {p[0] for p in PARTS}):
        raise ValueError("Не тот профиль встроенной прошивки")
    images = []
    for name, offset, maximum in PARTS:
        path = root / name
        if not 0 < path.stat().st_size <= maximum:
            raise ValueError("Неверный размер: " + name)
        data = path.read_bytes()
        if n.digest(data) != meta["sha256"][name]:
            raise ValueError("Встроенный образ повреждён: " + name)
        images.append((offset, data))
    return meta["commit"], tuple(images)


def install(device, firmware_dir, destination, confirm_erase, report=print):
    commit, images = load_bundled(firmware_dir)
    n.backup_before_erase(device, destination, confirm_erase, report)
    report("Записываю загрузчик, разметку и сразу игру: " + commit[:8])
    device.erase()
    device.write(images)
    n._compare(device, images)
    report("Запись сверена. Перезагружаю плату. На первом запуске она сама подготовит LittleFS.")
    device.reboot()
    report("Дождитесь главного меню. Запись проверена; запуск на плате проверьте по экрану.")
