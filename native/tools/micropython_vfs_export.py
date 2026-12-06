#!/usr/bin/env python3
"""Read-only on-device MicroPython VFS -> verified host ZIP.

Requires pyserial only for --port; parsing and tests use Python stdlib.
Raw REPL interrupts the current firmware application and executes a
temporary agent IN RAM; no code or files are written to device flash.

Example:
 python3 native/tools/micropython_vfs_export.py \
     --port /dev/ttyUSB0 --device-root / medve-vfs-export.zip

A full-chip 16 MiB image backup is a separate, mandatory migration gate.
Never flash the ZIP directly. Never provide a preexisting output archive.
"""
import argparse
import hashlib
from pathlib import Path
import tempfile
import time

from vfs_bundle import pack, scan_source, validate_rel, MAX_BYTES, MAX_FILES

PREFIX = "MVFS1"
MAX_PATH_BYTES = 1024
MAX_LINE = 1024 * 3

def decode_path(value):
    if len(value) > MAX_PATH_BYTES * 2 or len(value) % 2:
        raise ValueError("invalid path hex length")
    try:
        path = bytes.fromhex(value).decode("utf-8", "strict")
    except (UnicodeError, ValueError):
        raise ValueError("invalid UTF8 path framing")
    return validate_rel(path)

class Receiver:
    """Parse streaming serial records and write only to an empty staging root."""
    def __init__(self, root):
        if not root.is_dir() or any(root.iterdir()):
            raise ValueError("staging directory must exist and be empty")
        self.root = root
        self.seen = set()
        self.regular_files = set()
        self.directories = set()
        self.files = 0
        self.dirs = 0
        self.total = 0
        self.current = None
        self.file = None
        self.hasher = None
        self.file_size = 0
        self.file_read = 0
        self.started = False
        self.finished = False

    def _target(self, relative):
        return self.root.joinpath(*relative.split("/"))

    def _register(self, path, is_file):
        if path in self.seen:
            raise ValueError("duplicate VFS entry")
        for parent in Path(path).parents:
            if str(parent) in self.regular_files:
                raise ValueError("file is ancestor of entry")
        if is_file and any(p.startswith(path + "/") for p in self.seen):
            raise ValueError("file collides with existing directory contents")
        self.seen.add(path)
        if is_file:
            self.regular_files.add(path)
            self.files += 1
        else:
            self.directories.add(path)
            self.dirs += 1
        if len(self.seen) > MAX_FILES:
            raise ValueError("VFS entry limit exceeded")

    def feed(self, raw):
        if self.finished:
            raise ValueError("data after final marker")
        if isinstance(raw, bytes):
            if len(raw) > MAX_LINE: raise ValueError("overlong serial record")
            try:
                line = raw.decode("ascii").rstrip("\r\n")
            except UnicodeError:
                raise ValueError("non-ASCII serial framing")
        else:
            line = raw.rstrip("\r\n")
        if len(line) > MAX_LINE:
            raise ValueError("overlong serial line")
        if not self.started:
            if line != PREFIX: raise ValueError("missing protocol handshake")
            self.started = True
            return
        parts = line.split("\t")
        kind = parts[0]
        if kind == "D" and len(parts) == 2 and self.file is None:
            path = decode_path(parts[1])
            self._register(path, False)
            self._target(path).mkdir(parents=True, exist_ok=True)
        elif kind == "F" and len(parts) == 3 and self.file is None:
            path = decode_path(parts[1])
            if not parts[2].isdecimal() or len(parts[2]) > 9:
                raise ValueError("bad file length")
            size = int(parts[2])
            if size > MAX_BYTES or self.total + size > MAX_BYTES:
                raise ValueError("VFS logical size exceeded")
            self._register(path, True)
            target = self._target(path)
            target.parent.mkdir(parents=True, exist_ok=True)
            self.file = target.open("xb")
            self.current = path
            self.file_size = size
            self.file_read = 0
            self.hasher = hashlib.sha256()
        elif kind == "C" and len(parts) == 2 and self.file is not None:
            if not parts[1] or len(parts[1]) > 512 or len(parts[1]) % 2:
                raise ValueError("invalid chunk encoding")
            try:
                data = bytes.fromhex(parts[1])
            except ValueError:
                raise ValueError("invalid chunk hex")
            if len(data) > 256 or self.file_read + len(data) > self.file_size:
                raise ValueError("overlong file stream")
            self.file.write(data)
            self.file_read += len(data)
            self.hasher.update(data)
        elif kind == "H" and len(parts) == 2 and self.file is not None:
            if (self.file_read != self.file_size or len(parts[1]) != 64
                or self.hasher.hexdigest() != parts[1]):
                raise ValueError("file SHA256/length mismatch")
            self.file.close()
            self.file = None
            self.current = None
            self.total += self.file_read
            self.hasher = None
        elif kind == "X" and len(parts) == 4 and self.file is None:
            values = parts[1:]
            if any(not x.isdecimal() or len(x) > 10 for x in values):
                raise ValueError("bad final accounting")
            files, dirs, size = map(int, values)
            if (files, dirs, size) != (self.files, self.dirs, self.total):
                raise ValueError("incomplete VFS transfer; counts disagree")
            self.finished = True
        else:
            raise ValueError("invalid serial state or record")

    def close(self):
        if self.file is not None:
            self.file.close()
            self.file = None
        if not self.finished:
            raise ValueError("export was interrupted or incomplete")

def _read_until(s, delimiter, max_size=2048):
    result = bytearray()
    while not result.endswith(delimiter):
        x = s.read(1)
        if not x: raise TimeoutError("serial raw REPL response timed out")
        result.extend(x)
        if len(result) > max_size:
            raise ValueError("unexpected MicroPython REPL response")
    return bytes(result)

def serial_records(port, baud, root, agent_path, receiver):
    """Run agent only in raw REPL; verify EOF and an empty stderr."""
    try:
        import serial
    except ImportError as e:
        raise RuntimeError("pyserial is required: python -m pip install pyserial") from e
    source = agent_path.read_text(encoding="utf-8")
    if len(source.encode("utf-8")) > 16384:
        raise ValueError("agent exceeds RAM-only input limit")
    command = ("ROOT = " + repr(root) + "\n" + source + "\n").encode("utf-8")
    # Sender never creates a file on the MicroPython device.
    with serial.Serial(port, baudrate=baud, timeout=20, write_timeout=20) as s:
        raw_entered = False
        try:
            s.write(b"\x03\x03\x01")  # interrupt program; enter raw REPL
            prompt = _read_until(s, b">", 4096)
            if b"raw REPL" not in prompt:
                raise RuntimeError("device did not enter MicroPython raw REPL")
            raw_entered = True
            # Slow paced writes avoid UART receive-buffer overflow. Nothing
            # is stored on the device; command is executed from RAM.
            for offset in range(0, len(command), 64):
                s.write(command[offset:offset+64])
                s.flush()
                time.sleep(0.012)
            s.write(b"\x04")
            if _read_until(s, b"OK", 128) != b"OK":
                raise RuntimeError("MicroPython did not accept RAM command")
            # stdout is terminated by 0x04, not necessarily a newline.
            raw = bytearray()
            while True:
                byte = s.read(1)
                if not byte:
                    raise TimeoutError("serial output timed out")
                if byte == b"\x04":
                    if raw:
                        receiver.feed(bytes(raw))
                    break
                if byte == b"\n":
                    receiver.feed(bytes(raw))
                    raw.clear()
                else:
                    raw.extend(byte)
                    if len(raw) > MAX_LINE:
                        raise ValueError("device sent an overlong record")
            # stderr comes after first EOF, followed by its own EOF.
            stderr = _read_until(s, b"\x04", 2048)
            if stderr != b"\x04":
                raise RuntimeError("device reported an exception: " +
                                   repr(stderr[:400]))
            receiver.close()
        finally:
            # Even a timeout during the injected program must try to exit
            # raw REPL. Never issue CTRL-D (soft reset) here.
            if raw_entered:
                try:
                    s.write(b"\x03\x02")  # interrupt code, CTRL-B: friendly REPL
                    s.flush()
                except (OSError, TimeoutError):
                    pass

def capture_pass(port, baud, device_root, staging, agent):
    """Run one read-only pass and verify per-file device SHA256."""
    recv = Receiver(staging)
    try:
        serial_records(port, baud, device_root, agent, recv)
        if not recv.finished:
            raise ValueError("serial transfer did not end successfully")
        entries, total = scan_source(staging)
        if (sum(e["type"] == "file" for e in entries) != recv.files or
            sum(e["type"] == "dir" for e in entries) != recv.dirs or
            total != recv.total):
            raise ValueError("host inventory accounting mismatch")
        return entries, total
    finally:
        if recv.file is not None:
            recv.file.close()


def export_device(port, baud, device_root, archive, passes=2):
    if archive.exists() or archive.is_symlink():
        raise ValueError("archive already exists")
    if not archive.parent.is_dir():
        raise ValueError("archive parent does not exist")
    if not device_root.startswith("/") or ".." in device_root.split("/"):
        raise ValueError("device root must be an absolute MicroPython path")
    if passes != 2:
        raise ValueError("two independent export passes are required")
    agent = Path(__file__).with_name("micropython_vfs_agent.py")
    with tempfile.TemporaryDirectory(prefix=".medve-mp-export-",
                                     dir=archive.parent) as tmp:
        first = Path(tmp) / "first"
        second = Path(tmp) / "second"
        first.mkdir()
        second.mkdir()
        entries_a, count_a = capture_pass(port, baud, device_root,
                                          first, agent)
        entries_b, count_b = capture_pass(port, baud, device_root,
                                          second, agent)
        if entries_a != entries_b or count_a != count_b:
            raise ValueError("VFS changed between independent serial passes; "
                             "refusing to publish backup")
        # A third host scan during pack detects changes in the staging copy.
        manifest = pack(first, archive)
        if manifest["entries"] != entries_a or manifest["total_bytes"] != count_a:
            # Defensive: leave no published unverified archive.
            archive.unlink(missing_ok=True)
            raise ValueError("staging files changed during ZIP publication")
    return manifest

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True,
                        help="Serial port already exposing MicroPython REPL")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--device-root", required=True,
                        help="Explicit mounted legacy FAT/VFS root on device")
    parser.add_argument("archive", type=Path,
                        help="NEW ZIP output; refuses overwrite")
    args = parser.parse_args()
    if args.baud < 9600 or args.baud > 921600:
        parser.error("baudrate must be in [9600, 921600]")
    manifest = export_device(args.port, args.baud, args.device_root,
                             args.archive)
    print("READ-ONLY DEVICE EXPORT OK: %d entries, %d bytes, %s" %
          (len(manifest["entries"]), manifest["total_bytes"], args.archive))
    print("Two read-only device passes agreed. This ZIP is NOT a flash image. "
          "Also retain a 16 MiB chip backup.")

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, TimeoutError, RuntimeError) as error:
        raise SystemExit("VFS EXPORT FAILED: %s" % error)
