#!/usr/bin/env python3
"""N2i regression for read-only VFS compatibility and restoration audits."""
import hashlib
from pathlib import Path
import tempfile

from vfs_bundle import pack, restore
from vfs_compat_report import report
from vfs_restore_audit import audit

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    source = root / "legacy"
    source.mkdir()
    (source / "pip").mkdir()
    (source / "pip" / "state.json").write_text('{"food":0.5}', encoding="utf-8")
    (source / "zoo").mkdir()
    (source / "zoo" / "bear.bin").write_bytes(b"\x00\xff\x01\x80")
    (source / "settings.json").write_text(
        '{"wifi_password":"private-test-token"}', encoding="utf-8")
    (source / "mystery.bin").write_bytes(b"unchanged")
    (source / "empty").mkdir()
    archive = root / "backup.zip"
    pack(source, archive)

    inventory = report(archive)
    assert inventory["source_archive_sha256"] == hashlib.sha256(
        archive.read_bytes()).hexdigest()
    assert inventory["category_counts"]["pip"] >= 1
    assert inventory["category_counts"]["zoo"] >= 1
    assert inventory["category_counts"]["unclassified"] >= 1
    assert not inventory["migration_approved"]
    assert not inventory["conversion_performed"]
    assert not inventory["restore_to_device_performed"]
    assert len(inventory["release_blockers"]) >= 5
    assert "private-test-token" not in repr(inventory)
    assert all(row["disposition"] == "manual_review"
               for row in inventory["entries"])

    target = root / "restored"
    restore(archive, target)
    actual = audit(archive, target)
    assert actual["success"] and not actual["migration_approved"]
    assert actual["actual_entries"] == actual["expected_entries"]
    # Mutating a file changes the SHA256 even if its length is unchanged.
    (target / "zoo" / "bear.bin").write_bytes(b"\x00\xff\x01\x81")
    actual = audit(archive, target)
    assert not actual["success"]
    assert "zoo/bear.bin" in actual["different"]
    (target / "zoo" / "bear.bin").write_bytes(b"\x00\xff\x01\x80")
    (target / "mystery.bin").unlink()
    (target / "extra.tmp").write_bytes(b"unlisted")
    actual = audit(archive, target)
    assert not actual["success"]
    assert "mystery.bin" in actual["missing"]
    assert "extra.tmp" in actual["extra"]

    # Input archive is read-only throughout; report never changes its bytes.
    assert report(archive)["source_archive_sha256"] == (
        hashlib.sha256(archive.read_bytes()).hexdigest())

print("OK: N2i conservative compatibility inventory and exact restore "
      "audit detect changed, missing and extra files without flash writes")
