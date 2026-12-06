#!/usr/bin/env python3
"""Offline N2g tests: exact file-level VFS roundtrip, failures and hostile bundles."""
import io
import json
from pathlib import Path
import tempfile
import zipfile

from vfs_bundle import (pack, verify, restore, validate_rel,
                        MANIFEST, PREFIX, MAX_BYTES)

def fails(action, label):
    try:
        action()
    except (ValueError, KeyError, zipfile.BadZipFile):
        return
    raise AssertionError(f"unsafe operation accepted: {label}")

with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    old = root / "export"
    old.mkdir()
    (old / "Пип").mkdir()
    (old / "Пип" / "состояние.json").write_text(
        '{"очки":42,"mood":"доброе"}\n', encoding="utf-8"
    )
    (old / "Пип" / "0bytes.dat").write_bytes(b"")
    (old / "data").mkdir()
    (old / "data" / "manifest.json").write_bytes(b"legacy path allowed")
    (old / "binary.dat").write_bytes(bytes(range(256)) * 64)
    (old / "empty").mkdir()
    archive = root / "old-vfs.zip"
    meta = pack(old, archive)
    assert meta["format"] == "medve-vfs-files"
    assert len(meta["entries"]) == 7
    assert verify(archive) == meta
    restored = root / "restored"
    assert restore(archive, restored) == meta
    assert (restored / "Пип" / "состояние.json").read_bytes() == (
        old / "Пип" / "состояние.json").read_bytes()
    assert (restored / "binary.dat").read_bytes() == (
        old / "binary.dat").read_bytes()
    assert (restored / "empty").is_dir()
    fails(lambda: restore(archive, restored), "overwrite restored files")
    fails(lambda: pack(old, archive), "overwrite archive")
    for path in ("/root", "../secret", "a/../secret", "a//b",
                 "a\\b", "x/./y", "", "a\x00b"):
        fails(lambda p=path: validate_rel(p), path)

    (old / "escape").symlink_to(root)
    fails(lambda: pack(old, root / "symlink.zip"), "symlink export")
    (old / "escape").unlink()

    def malicious(manifest, files, filename):
        dest = root / filename
        with zipfile.ZipFile(dest, "w") as out:
            out.writestr(MANIFEST, json.dumps(manifest, sort_keys=True,
                            separators=(",",":")) + "\n")
            for name, body in files:
                out.writestr(name, body)
        return dest

    valid = json.loads(zipfile.ZipFile(archive).read(MANIFEST))
    with zipfile.ZipFile(archive) as z:
        contents = [(name, z.read(name)) for name in z.namelist()
                    if name != MANIFEST]
    bad = json.loads(json.dumps(valid))
    first_file = next(e for e in bad["entries"] if e["type"] == "file")
    first_file["sha256"] = "0" * 64
    damaged = malicious(bad, contents, "wrong-sha.zip")
    fails(lambda: verify(damaged), "wrong SHA256")

    broken = malicious(valid, contents + [(PREFIX + "../escape", b"bad")],
                       "traversal.zip")
    fails(lambda: restore(broken, root / "hijacked"), "unlisted traversal")
    assert not (root / "hijacked").exists()
    assert not (root / "escape").exists()

    duplicate = malicious(valid, contents + [contents[0]], "duplicate.zip")
    fails(lambda: verify(duplicate), "duplicate members")

    truncated = root / "truncated.zip"
    truncated.write_bytes(archive.read_bytes()[:500])
    fails(lambda: verify(truncated), "truncated ZIP")

    # Entire input must be exported from a mounted old firmware directory.
    fails(lambda: pack(root / "not-a-directory", root / "none.zip"),
          "missing export root")

print("OK: VFS bundle Unicode/binary/empty roundtrip, overwrite, symlink, "
      "traversal, checksum, duplicate and truncation tests")
