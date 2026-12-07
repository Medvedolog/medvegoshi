#!/usr/bin/env python3
"""Offline mutation tests for fresh-layout lab artifact creation.

All binaries are synthetic. NO target hardware or flashing is involved.
"""
from pathlib import Path
import json
import struct
import tempfile

from package_fresh_lab import (
    APP_CAPACITY, BundleError, PARTITION_OFFSET, INSTRUCTIONS, INSTRUCTIONS_V1,
    package, verify,
)
from verify_partition_binary import EXPECTED, FRESH_EXPECTED


def image(chip_id=9, size=96):
    data = bytearray(size)
    data[0:2] = b"\xe9\x01"  # ESP image magic, one segment
    struct.pack_into("<H", data, 12, chip_id)
    return bytes(data)


def table(entries):
    data = bytearray()
    for name, kind, subtype, offset, size in entries:
        data.extend(struct.pack(
            "<HBBII16sI", 0x50AA, kind, subtype, offset, size,
            name.encode("ascii").ljust(16, b"\x00"), 0))
    return (bytes(data) + b"\xff" * 4096)[:4096]


def rejects(fn, description):
    try:
        fn()
    except (ValueError, BundleError):
        return
    raise AssertionError(f"unsafe package accepted: {description}")


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    inputs = root / "input"
    inputs.mkdir()
    boot = inputs / "bootloader.bin"
    parts = inputs / "partitions.bin"
    app = inputs / "app.bin"
    out = root / "output"
    boot.write_bytes(image())
    parts.write_bytes(table(FRESH_EXPECTED))
    app.write_bytes(image(size=4096))

    good = package(boot, parts, app, out, "a" * 40)
    assert good["status"] == "LAB_ONLY_UNTESTED"
    assert good["automatic_flash_allowed"] is False
    assert good["destructive_partition_change"] is True
    assert good["components"]["partitions"]["flash_offset"] == f"0x{PARTITION_OFFSET:08x}"
    assert good["components"]["ota_0"]["flash_offset"] == "0x00020000"
    assert good["schema_version"] == 2
    assert good["nvs_namespaces"] == ["medve_pip", "medve_ryska", "medve_zoo"]
    assert verify(out) == good
    rejects(lambda: package(boot, parts, app, out, "b" * 40), "nonempty output")

    valid_app = app.read_bytes()
    valid_parts = parts.read_bytes()
    app.write_bytes(image(chip_id=0))
    rejects(lambda: package(boot, parts, app, root / "bad-chip", "b" * 40),
            "wrong target chip")
    app.write_bytes(valid_app)
    app.write_bytes(image(size=APP_CAPACITY + 1))
    rejects(lambda: package(boot, parts, app, root / "oversize", "b" * 40),
            "image too large for OTA_0")
    app.write_bytes(valid_app)
    parts.write_bytes(table(EXPECTED))
    rejects(lambda: package(boot, parts, app, root / "legacy", "b" * 40),
            "legacy FAT partition map")
    parts.write_bytes(valid_parts)
    rejects(lambda: package(boot, parts, app, root / "badsha", "xyz"),
            "invalid commit SHA")

    # Mutations AFTER packaging must be detected by the independent verifier.
    shipped_app = out / "medvegoshi_native.bin"
    shipped_app.write_bytes(b"\x00" + shipped_app.read_bytes()[1:])
    rejects(lambda: verify(out), "tampered app")
    shipped_app.write_bytes(valid_app)
    assert verify(out) == good

    meta_file = out / "FLASH-MANIFEST.json"
    meta = json.loads(meta_file.read_text(encoding="utf-8"))
    meta["components"]["ota_0"]["flash_offset"] = "0x00010000"
    meta_file.write_text(json.dumps(meta), encoding="utf-8")
    rejects(lambda: verify(out), "altered app offset")
    meta_file.write_text(json.dumps(good), encoding="utf-8")
    assert verify(out) == good

    warning_file = out / "README-LAB-ONLY.txt"
    old = dict(good, schema_version=1, nvs_namespaces=["medve_pip", "medve_ryska"])
    meta_file.write_text(json.dumps(old), encoding="utf-8")
    warning_file.write_text(INSTRUCTIONS_V1, encoding="utf-8")
    assert verify(out) == old
    meta_file.write_text(json.dumps(dict(old, schema_version=2)), encoding="utf-8")
    warning_file.write_text(INSTRUCTIONS, encoding="utf-8")
    rejects(lambda: verify(out), "schema 2 hides the Zoo namespace")
    meta_file.write_text(json.dumps(good), encoding="utf-8")
    assert verify(out) == good
    warning_file.unlink()
    rejects(lambda: verify(out), "deleted destructive-install warning")

print("OK: fresh lab kit metadata, hashes, chip ID, legacy rejection, offsets and warnings")
