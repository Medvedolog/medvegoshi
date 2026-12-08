#!/usr/bin/env python3
"""Package the optional speaker/Companion hardware test, never a flash installer."""
import argparse
import hashlib
from pathlib import Path
import re
import sys

from verify_partition_binary import FRESH_EXPECTED, inspect


ENABLED = frozenset({
    "FRESH_FILESYSTEM", "ZOO_COMPANION", "PIP_AUDIO", "ZOO_SPEAKER_BENCH",
})


def package(commit, config, app, table, reference, out):
    if re.fullmatch(r"[a-f0-9]{40}", commit) is None:
        raise ValueError("firmware commit must be a full lowercase SHA")
    raw_config = config.read_bytes()
    rows = re.findall(r"^CONFIG_MEDVE_NATIVE_(\w+)=(.*)$", raw_config.decode(), re.M)
    if len(dict(rows)) != len(rows) or dict(rows) != dict.fromkeys(ENABLED, "y"):
        raise ValueError("expected only fresh filesystem, speaker, Companion and combined bench opt-in")
    if b"CONFIG_IDF_TARGET=\"esp32s3\"" not in raw_config.splitlines():
        raise ValueError("expected ESP32-S3 sdkconfig")
    flash_table = table.read_bytes()
    inspect(flash_table, FRESH_EXPECTED)
    if flash_table != reference.read_bytes():
        raise ValueError("compiled partition table differs from the verified fresh image")
    image = app.read_bytes()
    if not 24 < len(image) < 0x300000 or image[:1] != b"\xe9" or image[12:14] != b"\x09\0":
        raise ValueError("not a fitting ESP32-S3 app")
    meta = f"""firmware_commit={commit}
board=lcdwiki-es3c28p
profile=fresh-dual-ota-littlefs-16m
contents=app-only
status=LAB_ONLY_UNTESTED
automatic_flash_allowed=false
"""
    instructions = """LAB ONLY: one app for an already provisioned 16 MiB LCDWIKI ES3C28P fresh layout.
Application ONLY. Never flash the reference partition table. No bootloader or installer included.
Verify the board, exact partition table, active OTA slot and backup before any manual application.
Speaker playback covers Pip and Zoo Explore. Companion for the 12 shared Zoo residents starts only from the game.
Microphone, autonomous voice, neural shadow LAB, startup tone and provisioning are not enabled.
Sound, touch and resource behavior still need a real-board test. Not for the legacy MicroPython layout.
"""
    files = {
        "medvegoshi_native.bin": image,
        "partition-table.reference.bin": flash_table,
        "sdkconfig": raw_config,
        "BUILD-PROFILE.txt": meta.encode(),
        "READ-ME-FIRST.txt": instructions.encode(),
    }
    out.mkdir()
    for name, data in files.items():
        (out / name).write_bytes(data)
    (out / "SHA256SUMS").write_text("".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in files.items()
    ), encoding="ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--commit", required=True)
    for name in ("config", "app", "table", "reference", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    try:
        package(**vars(parser.parse_args()))
    except (ValueError, OSError) as exc:
        print("Combined board bench refused:", exc, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
