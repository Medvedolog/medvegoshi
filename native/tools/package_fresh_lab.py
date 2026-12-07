#!/usr/bin/env python3
"""Build and validate a LAB-ONLY fresh-layout ESP32-S3 firmware bundle.

This tool does no flashing, erase, serial I/O or partition modification.
The shipped files are three separate ESP-IDF binaries with their exact
offsets. Never present them as a safe in-place MicroPython upgrade.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

from verify_partition_binary import FRESH_EXPECTED, inspect

BOARD_ID = "lcdwiki-es3c28p"
SOC = "esp32s3"
FLASH_BYTES = 16 * 1024 * 1024
APP_OFFSET = 0x20000
APP_CAPACITY = 0x300000
MAX_BOOTLOADER_BYTES = 0x8000
PARTITION_OFFSET = 0x8000
PARTITION_CAPACITY = 0x1000
IMAGE_CHIP_ID = 0x0009   # esp_image_header_t chip_id for ESP32-S3
SCHEMA = 2
NVS_NAMESPACES = {
    1: ["medve_pip", "medve_ryska"],
    2: ["medve_pip", "medve_ryska", "medve_zoo"],
}

PARTS = (
    ("bootloader", "bootloader.bin", 0x00000000, MAX_BOOTLOADER_BYTES),
    ("partitions", "partition-table.bin", PARTITION_OFFSET, PARTITION_CAPACITY),
    ("ota_0", "medvegoshi_native.bin", APP_OFFSET, APP_CAPACITY),
)

INSTRUCTIONS_V1 = """MedveGoshi Native / ES3C28P
LABORATORY BUILD - UNTESTED ON REAL HARDWARE

STOP: THIS IS NOT A ONE-CLICK FACTORY FIRMWARE OR AN IN-PLACE UPDATE.
This bundle changes the partition map to dual OTA + NVS + LittleFS.
A partition change can make existing MicroPython files, saves and the
old operating system inaccessible. Never apply without a verified full
flash backup, explicit acceptance of data loss and a recovery plan.

Only use with an identified LCDWIKI ES3C28P, ESP32-S3, 16 MiB flash.
The ROM chip ID alone CANNOT identify the physical display board.
Verify its printed board marking and full flash capacity separately.

No built-in flash commands are supplied. The accompanying manifest
records the three exact binary offsets, SHA256 sums and source commit.
ota_1 is intentionally NOT populated; otadata and userdata must not be
invented, formatted automatically or erased as a side effect of testing.

Pip and Ryska use separate NVS namespaces only on the fresh profile.
LittleFS provisioning is optional, manually confirmed and refuses to
format a nonempty volume. This package has no OS rollback guarantee.

Use only after hardware smoke tests and a properly reviewed installer
are available. README is intentionally a warning, not a flashing guide.
"""

INSTRUCTIONS = INSTRUCTIONS_V1.replace(
    "Pip and Ryska use separate NVS namespaces only on the fresh profile.",
    "Pip, Ryska and the adult Zoo use separate NVS namespaces on the fresh profile.\n"
    "Zoo uses an isolated key per actor; older MicroPython saves are not migrated."
)

class BundleError(ValueError):
    pass


def checksum(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def validate_esp_image(data: bytes, kind: str) -> None:
    if len(data) < 24 or data[0] != 0xE9:
        raise BundleError(f"{kind}: missing ESP-IDF image header")
    if not (1 <= data[1] <= 16):
        raise BundleError(f"{kind}: implausible segment count")
    chip = int.from_bytes(data[12:14], "little")
    if chip != IMAGE_CHIP_ID:
        raise BundleError(f"{kind}: chip ID {chip:#x}, expected ESP32-S3")


def checked_components(blobs: dict[str, bytes]):
    if set(blobs) != {p[0] for p in PARTS}:
        raise BundleError("missing or unexpected image")
    inspect(blobs["partitions"], expected=FRESH_EXPECTED)
    validate_esp_image(blobs["bootloader"], "bootloader")
    validate_esp_image(blobs["ota_0"], "ota_0")
    components = {}
    for kind, filename, offset, capacity in PARTS:
        binary = blobs[kind]
        if len(binary) == 0 or len(binary) > capacity:
            raise BundleError(f"{kind}: {len(binary)} bytes exceeds offset budget {capacity}")
        if offset + len(binary) > FLASH_BYTES:
            raise BundleError(f"{kind}: outside 16 MiB flash")
        components[kind] = {
            "file": filename,
            "flash_offset": f"0x{offset:08x}",
            "bytes": len(binary),
            "sha256": checksum(binary),
        }
    return components


def new_manifest(source_sha: str, components: dict) -> dict:
    if not re.fullmatch(r"[a-fA-F0-9]{40}", source_sha):
        raise BundleError("source commit must be a full 40-char SHA")
    return {
        "schema_version": SCHEMA,
        "board_id": BOARD_ID,
        "chip": SOC,
        "flash_size_bytes": FLASH_BYTES,
        "flash_profile": "fresh-dual-ota-littlefs-16m",
        "status": "LAB_ONLY_UNTESTED",
        "automatic_flash_allowed": False,
        "destructive_partition_change": True,
        "firmware_commit": source_sha.lower(),
        "nvs_namespaces": NVS_NAMESPACES[SCHEMA].copy(),
        "components": components,
    }


def package(bootloader: Path, partitions: Path, app: Path,
            output: Path, source_sha: str) -> dict:
    blobs = dict(zip(("bootloader", "partitions", "ota_0"),
                     (p.read_bytes() for p in (bootloader, partitions, app))))
    components = checked_components(blobs)
    manifest = new_manifest(source_sha, components)
    if output.exists() and any(output.iterdir()):
        raise BundleError("output must be an empty directory")
    output.mkdir(parents=True, exist_ok=True)
    for name in ("bootloader", "partitions", "ota_0"):
        (output / components[name]["file"]).write_bytes(blobs[name])
    (output / "FLASH-MANIFEST.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    (output / "README-LAB-ONLY.txt").write_text(INSTRUCTIONS, encoding="utf-8")
    (output / "SHA256SUMS").write_text(
        "".join(f'{components[name]["sha256"]}  {components[name]["file"]}\n'
                for name in ("bootloader", "partitions", "ota_0")),
        encoding="ascii")
    verify(output)
    return manifest


def verify(directory: Path) -> dict:
    try:
        meta = json.loads((directory / "FLASH-MANIFEST.json").read_text(
            encoding="utf-8"))
        schema = meta["schema_version"]
        if (type(schema) is not int or schema not in NVS_NAMESPACES or meta["board_id"] != BOARD_ID
            or meta["chip"] != SOC or meta["flash_size_bytes"] != FLASH_BYTES
            or meta["flash_profile"] != "fresh-dual-ota-littlefs-16m"
            or meta["status"] != "LAB_ONLY_UNTESTED"
            or meta["automatic_flash_allowed"] is not False
            or meta["destructive_partition_change"] is not True
            or meta["nvs_namespaces"] != NVS_NAMESPACES[schema]):
            raise BundleError("unsafe or unexpected manifest metadata")
        if not re.fullmatch(r"[a-f0-9]{40}", meta["firmware_commit"]):
            raise BundleError("bad source commit in manifest")
        listed = meta["components"]
        if set(listed) != {name for name, _, _, _ in PARTS}:
            raise BundleError("unexpected components in manifest")
        blobs = {}
        for name, filename, offset, capacity in PARTS:
            entry = listed[name]
            if entry["file"] != filename or entry["flash_offset"] != f"0x{offset:08x}":
                raise BundleError(f"{name}: wrong flash address or filename")
            path = directory / filename
            data = path.read_bytes()
            if len(data) != entry["bytes"] or checksum(data) != entry["sha256"]:
                raise BundleError(f"{name}: checksum or file size mismatch")
            blobs[name] = data
        actual = checked_components(blobs)
        if actual != listed:
            raise BundleError("manifest is inconsistent with binary offsets")
        expected_sums = "".join(
            f'{actual[name]["sha256"]}  {actual[name]["file"]}\n'
            for name in ("bootloader", "partitions", "ota_0"))
        if (directory / "SHA256SUMS").read_text(encoding="ascii") != expected_sums:
            raise BundleError("SHA256SUMS mismatch")
        expected_notice = INSTRUCTIONS_V1 if schema == 1 else INSTRUCTIONS
        if (directory / "README-LAB-ONLY.txt").read_text(encoding="utf-8") != expected_notice:
            raise BundleError("missing or altered installation warning")
        return meta
    except (OSError, KeyError, TypeError, json.JSONDecodeError) as error:
        raise BundleError(f"invalid firmware kit: {error}") from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    make = commands.add_parser("package", help="assemble a lab-only bundle")
    make.add_argument("--bootloader", type=Path, required=True)
    make.add_argument("--partitions", type=Path, required=True)
    make.add_argument("--app", type=Path, required=True)
    make.add_argument("--output", type=Path, required=True)
    make.add_argument("--source-sha", required=True)
    check = commands.add_parser("verify", help="validate an existing bundle")
    check.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "package":
            meta = package(args.bootloader, args.partitions, args.app,
                           args.output, args.source_sha)
        else:
            meta = verify(args.directory)
        print(f"OK: ES3C28P LAB-ONLY fresh kit, SHA {meta['firmware_commit']}, "
              "3 separately checked images, not installable automatically")
    except (BundleError, ValueError, OSError) as exc:
        parser.exit(1, f"UNSAFE LAB KIT: {exc}\n")


if __name__ == "__main__":
    main()
