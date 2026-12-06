#!/usr/bin/env python3
"""Fail closed unless the actual ESP-IDF partition-table BIN is legacy-safe.

Offline inspection only. Does not access a serial device or modify flash.
Reads 32-byte ESP-IDF partition-table entries, validates exact offsets,
lengths, types, subtypes, table termination, and overlap. MD5 trailer is
permitted, but no new partition may be added silently.
"""
import argparse
from pathlib import Path
import struct
import sys

ENTRY_BYTES = 32
MAGIC = b"\xaa\x50"
MD5_MAGIC = b"\xeb\xeb"
EXPECTED = (
    ("nvs", 0x01, 0x02, 0x9000, 0x6000),
    ("phy_init", 0x01, 0x01, 0xF000, 0x1000),
    ("factory", 0x00, 0x00, 0x10000, 0x1F0000),
    ("vfs", 0x01, 0x81, 0x200000, 0xE00000),
)

FRESH_EXPECTED = (
    ("nvs", 0x01, 0x02, 0x9000, 0x6000),
    ("otadata", 0x01, 0x00, 0xF000, 0x2000),
    ("phy_init", 0x01, 0x01, 0x11000, 0x1000),
    ("ota_0", 0x00, 0x10, 0x20000, 0x300000),
    ("ota_1", 0x00, 0x11, 0x320000, 0x300000),
    ("userdata", 0x01, 0x83, 0x620000, 0x9E0000),
)

def inspect(data: bytes, expected=EXPECTED):
    if not data or len(data) % ENTRY_BYTES:
        raise ValueError("invalid partition table file length")
    entries = []
    terminated = False
    for at in range(0, len(data), ENTRY_BYTES):
        raw = data[at:at + ENTRY_BYTES]
        if raw == b"\xff" * ENTRY_BYTES:
            terminated = True
            if any(c != 0xff for c in data[at:]):
                raise ValueError("unexpected data after table terminator")
            break
        if raw[:2] == MD5_MAGIC:
            # ESP-IDF appends a 32-byte MD5 trailer before FF padding.
            if raw[2:16] != b"\xff" * 14:
                raise ValueError("unexpected MD5 trailer layout")
            continue
        if raw[:2] != MAGIC:
            raise ValueError(f"unrecognised partition record at {at:#x}")
        typ, subtype, offset, size, name_raw, flags = struct.unpack(
            "<BBII16sI", raw[2:])
        name = name_raw.split(b"\0", 1)[0].decode("ascii")
        if flags:
            raise ValueError(f"unexpected flags in partition {name}: {flags:#x}")
        entries.append((name, typ, subtype, offset, size))
    if not terminated:
        raise ValueError("missing erased table terminator")
    if tuple(entries) != expected:
        raise ValueError(f"unexpected compiled partitions: {entries!r}")
    for i, a in enumerate(entries):
        _, _, _, start, size = a
        if not size or start % 4096 or size % 4096 or start + size > 16 * 1024 * 1024:
            raise ValueError(f"bad range: {a}")
        for b in entries[i+1:]:
            bstart, bsize = b[3], b[4]
            if not (start + size <= bstart or bstart + bsize <= start):
                raise ValueError(f"overlap: {a} versus {b}")
    return entries

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("partition_bin", type=Path)
    parser.add_argument("--profile", choices=["legacy","fresh"], default="legacy")
    args = parser.parse_args()
    expected = FRESH_EXPECTED if args.profile == "fresh" else EXPECTED
    parts = inspect(args.partition_bin.read_bytes(), expected=expected)
    print("OK: actual partition BIN matches " + args.profile + " exact layout")
    for name, _, _, at, count in parts:
        print(f"  {name:10s} {at:#010x} + {count:#010x}")

if __name__ == "__main__":
    try:
        main()
    except (ValueError, UnicodeError) as error:
        print(f"UNSAFE PARTITION BIN: {error}", file=sys.stderr)
        sys.exit(1)
