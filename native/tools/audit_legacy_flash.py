#!/usr/bin/env python3
"""Read-only audit of a *complete* ES3C28P 16 MiB flash dump.

Usage: python3 native/tools/audit_legacy_flash.py backup-16mb.bin

The script never alters the supplied image. It always reports
"migration_approved": false: an erased flash tail cannot prove that
a mounted FAT filesystem can safely be shortened.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

FLASH_BYTES = 16 * 1024 * 1024
VFS_OFFSET = 0x200000
TAIL_OFFSET = 0xFE0000
TAIL_BYTES = FLASH_BYTES - TAIL_OFFSET
SECTOR_BYTES = 4096

def audit(raw: bytes) -> dict:
    if len(raw) != FLASH_BYTES:
        raise ValueError(f"expected exactly {FLASH_BYTES} bytes, got {len(raw)}")
    tail = raw[TAIL_OFFSET:]
    sectors = [
        {"offset": hex(TAIL_OFFSET + at),
         "non_erased_bytes": sum(byte != 0xff for byte in tail[at:at+SECTOR_BYTES])}
        for at in range(0, TAIL_BYTES, SECTOR_BYTES)
    ]
    non_erased = sum(s["non_erased_bytes"] for s in sectors)
    return {
        "flash_size": FLASH_BYTES,
        "sha256": hashlib.sha256(raw).hexdigest(),
        "legacy_vfs_offset": hex(VFS_OFFSET),
        "proposed_native_store_offset": hex(TAIL_OFFSET),
        "proposed_native_store_bytes": TAIL_BYTES,
        "tail_non_erased_bytes": non_erased,
        "tail_sector_count": len(sectors),
        "tail_sectors_with_non_erased_bytes": [
            item for item in sectors if item["non_erased_bytes"] > 0
        ],
        "migration_approved": False,
        "result": "TAIL_CONTAINS_DATA" if non_erased else "TAIL_APPEARS_ERASED",
        "warning": (
            "Do not shrink the legacy FAT/VFS based on this scan. "
            "An erased tail does not prove filesystem metadata and "
            "cluster allocation are safe. Export and verify every file, "
            "restore into a fresh filesystem, and preserve the original "
            "complete 16 MiB backup."
        ),
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("backup_image", type=Path)
    args = parser.parse_args()
    size = args.backup_image.stat().st_size
    if size != FLASH_BYTES:
        raise ValueError(f"not a full 16 MiB backup ({size} bytes)")
    print(json.dumps(audit(args.backup_image.read_bytes()),
                     ensure_ascii=False, indent=2))

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        print(f"BACKUP AUDIT FAILED: {error}", file=sys.stderr)
        sys.exit(1)
