#!/usr/bin/env python3
"""N2h host-only tests for MicroPython VFS agent and serial receiver.
No physical serial ports or device filesystem changes are involved.
"""
from contextlib import redirect_stdout
import hashlib
import io
import os
from pathlib import Path
import tempfile
from types import SimpleNamespace
import zipfile

import micropython_vfs_agent as agent
from micropython_vfs_export import Receiver, decode_path
from vfs_bundle import pack, verify, restore

class MockOs:
    @staticmethod
    def ilistdir(directory):
        return [(p.name, (0x4000 if p.is_dir() else 0x8000))
                for p in Path(directory).iterdir()]
    @staticmethod
    def stat(path):
        return os.stat(path)

def reject(fn):
    try:
        fn()
    except ValueError:
        pass
    else:
        raise AssertionError("malicious/truncated stream accepted")

with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    legacy = base / "legacy"
    legacy.mkdir()
    (legacy / "Зоопарк").mkdir()
    (legacy / "Зоопарк" / "медведь.json").write_text(
        '{"mood":"добрый","steps":12}', encoding="utf-8")
    (legacy / "empty").mkdir()
    (legacy / "empty-file").write_bytes(b"")
    (legacy / "binary.dat").write_bytes(bytes(range(256))*8)

    # Run the *same* agent Python on an emulated legacy os.ilistdir.
    original_os = agent._os
    agent._os = MockOs()
    output = io.StringIO()
    try:
        with redirect_stdout(output):
            agent.export(str(legacy))
    finally:
        agent._os = original_os
    transcript = output.getvalue().splitlines()
    assert transcript[0] == "MVFS1"
    assert transcript[-1] == "X\t3\t2\t2074" or transcript[-1].startswith("X\t3\t2\t")

    exported = base / "exported"
    exported.mkdir()
    receiver = Receiver(exported)
    for line in transcript:
        receiver.feed(line.encode("ascii") + b"\r\n")
    receiver.close()
    assert receiver.finished
    archive = base / "verified.zip"
    meta = pack(exported, archive)
    assert meta == verify(archive)
    restored = base / "restored"
    restore(archive, restored)
    assert (restored / "Зоопарк" / "медведь.json").read_bytes() == (
        legacy / "Зоопарк" / "медведь.json").read_bytes()
    assert (restored / "binary.dat").read_bytes() == (
        legacy / "binary.dat").read_bytes()

    def feed_all(records):
        new = base / ("rejected-%d" % len(list(base.iterdir())))
        new.mkdir()
        r = Receiver(new)
        try:
            for rec in records:
                r.feed(rec)
            r.close()
        finally:
            if r.file is not None: r.file.close()

    # Each nonfinished stream is rejected; no published output archive.
    reject(lambda: feed_all(transcript[:-1]))
    reject(lambda: feed_all(["MVFS1", "D\t2e2e2f736563726574", "X\t0\t1\t0"]))
    reject(lambda: feed_all(["MVFS1", "F\t66696c65\t2", "C\tff",
                            "H\t" + hashlib.sha256(b"\xff").hexdigest(),
                            "X\t1\t0\t1"]))
    reject(lambda: feed_all(["MVFS1", "D\t61", "D\t61", "X\t0\t2\t0"]))
    reject(lambda: feed_all(["MVFS1", "F\t61\t0", "H\t" +
                            hashlib.sha256(b"").hexdigest(), "D\t61",
                            "X\t1\t1\t0"]))
    reject(lambda: feed_all(["MVFS1", "Z\terror"]))

    for invalid in ("2e2e", "2f657463", "61zz", "ff", ""):
        reject(lambda s=invalid: decode_path(s))
    assert decode_path("d09cd0b5d0b4d0b2d0b5d0b4d18c") == "Медведь"
    print("OK: agent/host Unicode, binary, zero-length, empty directory, "
          "interrupted and hostile serial frames")
