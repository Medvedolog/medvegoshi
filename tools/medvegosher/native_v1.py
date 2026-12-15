"""One-stage Native V1 installer for an independently pinned CI archive.

The ESP32 ROM can check chip, flash size and security, not board revision.
Do not start this path until the operator visually confirms Waveshare V1.
"""
import argparse
from dataclasses import dataclass
import io
import json
import os
from pathlib import Path
import re
from zipfile import ZipFile

from native.tools.verify_partition_binary import FRESH_EXPECTED, inspect
from tools.medvegosher import native_fresh as n

BOARD = "waveshare-amoled-18-v1"
ARCHIVE = "firmware.zip"
PIN = "archive.sha256"
BACKUP_RECEIPT = "original-flash-receipt.json"
ZIP_MAX = 8 * 1024 * 1024
PARTS = (
    ("bootloader/bootloader.bin", 0x0, 0x8000),
    ("partition_table/partition-table.bin", 0x8000, 0x1000),
    ("ota_data_initial.bin", 0xF000, 0x2000),
    ("medvegoshi_native.bin", 0x20000, 0x300000),
)
METADATA_LIMITS = {
    "flash_args": 4096,
    "BUILD-CONFIG.txt": 256 * 1024,
    "READ-ME-FIRST.md": 32 * 1024,
    "LICENSES.txt": 64 * 1024,
    "SOURCE-COMMIT.txt": 128,
    "SHA256SUMS": 4096,
}
LIMITS = {**{name: limit for name, _, limit in PARTS}, **METADATA_LIMITS}


@dataclass(frozen=True)
class Kit:
    commit: str
    audio: bool
    wifi: bool
    images: tuple[tuple[int, bytes], ...]


def normalized_digest(value):
    expected = value.strip().removeprefix("sha256:").lower()
    if not re.fullmatch(r"[a-f0-9]{64}", expected):
        raise ValueError("Нет доверенного SHA256 комплекта AMOLED V1")
    return expected


def _read_bounded(path, maximum):
    with Path(path).open("rb") as f:
        blob = f.read(maximum + 1)
    if not 0 < len(blob) <= maximum:
        raise ValueError("Неверный размер: " + Path(path).name)
    return blob


def _check_file_hashes(files):
    sums = {}
    for line in files["SHA256SUMS"].decode("ascii").splitlines():
        match = re.fullmatch(r"([a-f0-9]{64})  (\S+)", line)
        if not match or match[2] in sums:
            raise ValueError("Неверный список SHA256 AMOLED V1")
        sums[match[2]] = match[1]
    if set(sums) != set(files) - {"SHA256SUMS"}:
        raise ValueError("SHA256 указаны не для всех файлов AMOLED V1")
    for name, digest in sums.items():
        if n.digest(files[name]) != digest:
            raise ValueError("Неверный SHA256: " + name)


def _check_flash_args(body):
    flags, *records = body.decode("ascii").splitlines()
    words = flags.split()
    if len(words) != 6 or dict(zip(words[::2], words[1::2])) != {
        "--flash_mode": "dio", "--flash_freq": "80m", "--flash_size": "16MB",
    }:
        raise ValueError("Неверные параметры Flash AMOLED V1")
    parts = {name: address for name, address, _ in PARTS}
    found = {}
    for line in records:
        if not line.strip():
            continue
        address, name = line.split()
        if name in found:
            raise ValueError("Повтор записи в flash_args")
        found[name] = int(address, 16)
    if found != parts:
        raise ValueError("Неверные адреса AMOLED V1")
    # flash_args is never executed; install only the fixed offsets in PARTS.


def _parse_kit(blob, archive_digest, source_commit=None):
    if n.digest(blob) != normalized_digest(archive_digest):
        raise ValueError("SHA256 ZIP не совпадает с утверждённым комплектом AMOLED V1")
    with ZipFile(io.BytesIO(blob)) as archive:
        members = archive.infolist()
        if len(members) != len(LIMITS) or {i.filename for i in members} != set(LIMITS):
            raise ValueError("Неподходящий набор файлов AMOLED V1")
        if any(not 0 < i.file_size <= LIMITS[i.filename] for i in members):
            raise ValueError("Недопустимый размер файла AMOLED V1")
        files = {i.filename: archive.read(i) for i in members}
    _check_file_hashes(files)
    _check_flash_args(files["flash_args"])
    commit = files["SOURCE-COMMIT.txt"].decode("ascii").strip()
    if not re.fullmatch(r"[a-f0-9]{40}", commit) or (source_commit is not None and commit != source_commit):
        raise ValueError("Неверный исходный коммит AMOLED V1")
    config = files["BUILD-CONFIG.txt"].decode("utf-8").splitlines()
    required = {
        'CONFIG_ESPTOOLPY_FLASHSIZE="16MB"',
        "CONFIG_MEDVE_NATIVE_AMOLED_V1=y",
        "CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM=y",
        "CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=y",
        "CONFIG_MEDVE_NATIVE_ZOO_COMPANION=y",
    }
    if not required.issubset(config) or "CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK=y" in config:
        raise ValueError("Неверный профиль ESP-IDF или включено автоформатирование")
    inspect(files["partition_table/partition-table.bin"], FRESH_EXPECTED)
    if files["ota_data_initial.bin"] != b"\xff" * 0x2000:
        raise ValueError("Неверный начальный блок OTA AMOLED V1")
    for name in ("bootloader/bootloader.bin", "medvegoshi_native.bin"):
        image = files[name]
        # ESP32-S3 (chip id 9), DIO, 16 MiB, 80 MHz; match bytes to flash_args.
        if len(image) < 24 or image[0] != 0xe9 or image[2:4] != b"\x02\x4f" or image[12:14] != b"\x09\x00":
            raise ValueError("Неверный заголовок ESP32-S3/16 МиБ: " + name)
    return Kit(commit, "CONFIG_MEDVE_NATIVE_PIP_AUDIO=y" in config,
               "CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI=y" in config,
               tuple((offset, files[name]) for name, offset, _ in PARTS))


def load_bundled(root, archive=None):
    """The frozen resource provides the expected digest; the ZIP never does."""
    root = Path(root)
    expected = _read_bounded(root / PIN, 100).decode("ascii")
    blob = _read_bounded(archive if archive is not None else root / ARCHIVE, ZIP_MAX)
    return _parse_kit(blob, expected)


def install(device, kit, destination, confirm_erase, report=print):
    """Called only with a verified Kit, revision consent, and an already probed ROM."""
    digest = n.backup_before_erase(device, destination, confirm_erase, report)
    # This is local provenance for the original dump, not a restore command.
    receipt = {
        "schema": 1, "board_profile": BOARD, "target_commit": kit.commit,
        "backup": n.BACKUP, "flash_bytes": n.FLASH_BYTES, "sha256": digest,
        "same_board_id_sha256": n.digest(b"medvegosher-v1-flash-backup:" +
                                         bytes.fromhex(device.mac)),
    }
    with (Path(destination) / BACKUP_RECEIPT).open("x", encoding="utf-8") as f:
        json.dump(receipt, f, indent=2, sort_keys=True)
        f.write("\n")
        f.flush()
        os.fsync(f.fileno())
    report("AMOLED V1: чистая установка " + kit.commit[:8])
    device.erase()
    device.write(kit.images)
    n._compare(device, kit.images)
    device.reboot()
    report("Запись сверена. Проверьте запуск на экране. "
           "На чистой плате подготовьте LittleFS в меню «Хранилище (новое)».")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("digest", help="SHA256 из доверенного ответа GitHub Actions")
    parser.add_argument("--source-commit", help="Ожидаемый SHA сборки")
    parser.add_argument("--embed", type=Path, help="Новая папка для включения в EXE")
    args = parser.parse_args()
    digest = normalized_digest(args.digest)
    blob = _read_bounded(args.archive, ZIP_MAX)
    kit = _parse_kit(blob, digest, args.source_commit)
    if args.embed is not None:
        args.embed.mkdir(parents=True, exist_ok=False)
        (args.embed / ARCHIVE).write_bytes(blob)
        (args.embed / PIN).write_text(digest + "\n", encoding="ascii")
    print(f"AMOLED V1 validated: {kit.commit}; audio={kit.audio}, wifi={kit.wifi}")


if __name__ == "__main__":
    main()
