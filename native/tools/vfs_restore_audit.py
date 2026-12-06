#!/usr/bin/env python3
"""N2i read-only comparison: verified migration archive vs restored directory.

Unlike vfs_bundle.restore, this tool does NOT create or modify any file.
It checks each restored relative path/type/size/SHA256 against the original
source manifest; extra, missing or different entries are hard failures.
"""
import argparse
import json
from pathlib import Path
import sys
import zipfile

from vfs_bundle import verify, scan_source

def audit(archive: Path, restored: Path):
    manifest = verify(archive)
    entries, byte_count = scan_source(restored)
    expected = manifest["entries"]
    expected_by_path = {row["path"]: row for row in expected}
    actual_by_path = {row["path"]: row for row in entries}
    missing = sorted(set(expected_by_path) - set(actual_by_path))
    extra = sorted(set(actual_by_path) - set(expected_by_path))
    changed = sorted(path for path in set(expected_by_path) & set(actual_by_path)
                     if expected_by_path[path] != actual_by_path[path])
    ok = not (missing or extra or changed) and byte_count == manifest["total_bytes"]
    return {
        "format": "medve-vfs-restore-audit",
        "version": 1,
        "success": ok,
        "expected_entries": len(expected),
        "actual_entries": len(entries),
        "expected_total_bytes": manifest["total_bytes"],
        "actual_total_bytes": byte_count,
        "missing": missing, "extra": extra, "different": changed,
        "device_flash_modified": False,
        "migration_approved": False,
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("restored_directory", type=Path)
    args = parser.parse_args()
    result = audit(args.archive, args.restored_directory)
    print(json.dumps(result, indent=2, ensure_ascii=False))
    if not result["success"]:
        sys.exit(2)

if __name__ == "__main__":
    try: main()
    except (ValueError, KeyError, OSError, UnicodeError,
            zipfile.BadZipFile) as error:
        print(f"RESTORE AUDIT FAILED: {error}", file=sys.stderr)
        sys.exit(1)
