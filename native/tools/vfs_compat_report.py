#!/usr/bin/env python3
"""N2i offline read-only compatibility inventory for legacy MedveGoshi VFS.

Input is an N2g/N2h verified ZIP bundle. No device connection, no writes to
firmware, no conversion of unknown formats, and no content disclosure.

All paths are heuristics only; file names cannot establish save schema.
Output is deterministic JSON for a human migration review, not an
automatic approval or an executable restoration plan.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import zipfile

from vfs_bundle import verify, MANIFEST

SCHEMA = "medve-vfs-compat-report"
VERSION = 1

# Heuristics. Never infer compatibility from file names.
CATEGORIES = (
    ("pip", ("pip", "пип", "keypet")),
    ("zoo", ("zoo", "зоопарк", "животн", "pet", "питом")),
    ("settings", ("config", "setting", "настройк", "wifi", "credential",
                  "secret", "token", "password")),
    ("catwalk", ("catwalk", "кот", "cat")),
)

def classify(path):
    name = path.casefold()
    matched = [category for category, tokens in CATEGORIES
               if any(word in name for word in tokens)]
    if not matched:
        return "unclassified", "manual_review"
    if len(matched) != 1:
        return "ambiguous", "manual_review"
    return matched[0], "manual_review"

def report(archive):
    manifest = verify(Path(archive))
    entries = []
    counts = {name: 0 for name, _ in CATEGORIES}
    counts.update({"ambiguous": 0, "unclassified": 0})
    file_bytes = 0

    # Cross-check archive content after verify(); read no payloads in the
    # report stage. The ZIP is used only as inventory, not as code.
    for entry in manifest["entries"]:
        category, disposition = classify(entry["path"])
        counts[category] += 1
        record = {"path": entry["path"], "type": entry["type"],
                  "category": category, "disposition": disposition}
        if entry["type"] == "file":
            record["size"] = entry["size"]
            record["sha256"] = entry["sha256"]
            file_bytes += entry["size"]
        entries.append(record)
    assert file_bytes == manifest["total_bytes"]

    archive_sha = hashlib.sha256(Path(archive).read_bytes()).hexdigest()
    return {
        "format": SCHEMA, "version": VERSION,
        "source_archive_sha256": archive_sha,
        "source_bundle_version": manifest["version"],
        "entry_count": len(entries),
        "file_bytes": file_bytes,
        "category_counts": counts,
        "entries": entries,
        "conversion_performed": False,
        "restore_to_device_performed": False,
        "migration_approved": False,
        "release_blockers": [
            "Backup of complete original 16MiB flash not independently confirmed",
            "Source MicroPython VFS inventory completeness not hardware-verified",
            "Legacy Pip/Zoo/settings formats not mapped to native C schemas",
            "No target device file-level restore and byte-for-byte readback",
            "New partition map, FAT mount and power-loss tests not hardware-validated",
        ],
        "policy": (
            "Names are heuristic hints, never proof of schema compatibility. "
            "Preserve every original file byte-for-byte; unknown files remain "
            "manual-review blockers. This report is not authorization to flash."
        ),
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--out", type=Path,
                        help="New report file; refuses overwrite, otherwise stdout")
    args = parser.parse_args()
    result = report(args.archive)
    data = json.dumps(result, sort_keys=True, indent=2, ensure_ascii=False) + "\n"
    if args.out:
        with args.out.open("x", encoding="utf-8") as handle:
            handle.write(data)
        print(f"Compatibility inventory written: {args.out}")
    else:
        print(data, end="")

if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError, UnicodeError,
            zipfile.BadZipFile) as error:
        print(f"VFS COMPATIBILITY REPORT FAILED: {error}", file=sys.stderr)
        sys.exit(1)
