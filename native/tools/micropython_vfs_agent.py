"""Read-only, in-RAM MicroPython VFS serial export agent (N2h).

The host sends this code through raw REPL; it is NEVER copied to device VFS.
Only os.ilistdir, os.stat, open(path, 'rb'), and stdout are used.
Protocol:
  MVFS1                    handshake
  D <TAB> hex-UTF8-path    directory
  F <TAB> hex-path <TAB> decimal-bytes
  C <TAB> hex-file-chunk   0..256 bytes
  H <TAB> sha256hex        end of current file
  X <TAB> files <TAB> directories <TAB> bytes
Any exception aborts the stream (raw-REPL stderr) and host discards staging.
"""
try:
    import uos as _os
except ImportError:
    import os as _os
try:
    import ubinascii as _hex
except ImportError:
    import binascii as _hex
try:
    import uhashlib as _sha
except ImportError:
    import hashlib as _sha

_CHUNK = 256
_LIMIT = 14 * 1024 * 1024
_MAX_ENTRIES = 100000

def _h(data):
    return _hex.hexlify(data).decode("ascii")

def export(root):
    if not isinstance(root, str) or not root.startswith("/") or ".." in root.split("/"):
        raise ValueError("absolute root required, no ..")
    if len(root) > 160:
        raise ValueError("root too long")
    if root != "/":
        root = root.rstrip("/")
    print("MVFS1")
    files = 0
    dirs = 0
    total = 0
    # Stack prevents recursive Python calls on low-stack MicroPython boards.
    stack = [("", root)]
    while stack:
        rel, directory = stack.pop()
        listed = list(_os.ilistdir(directory))
        # Never silently ignore an unknown node; FAT names are str.
        listed.sort(key=lambda e: e[0])
        for item in reversed(listed):
            name = item[0]
            if (not isinstance(name, str) or not name or name in (".", "..")
                or "/" in name or "\\" in name or "\x00" in name):
                raise ValueError("unsafe filesystem entry")
            path = rel + name
            if len(path.encode("utf-8")) > 1024:
                raise ValueError("path too long")
            full = directory.rstrip("/") + "/" + name
            mode = int(item[1]) & 0xF000
            if mode == 0x4000:
                dirs += 1
                if files + dirs > _MAX_ENTRIES: raise ValueError("entry limit")
                print("D\t" + _h(path.encode("utf-8")))
                stack.append((path + "/", full))
            elif mode == 0x8000:
                files += 1
                if files + dirs > _MAX_ENTRIES: raise ValueError("entry limit")
                count = int(_os.stat(full)[6])
                if count < 0 or count > _LIMIT or total + count > _LIMIT:
                    raise ValueError("VFS size limit exceeded")
                print("F\t%s\t%d" % (_h(path.encode("utf-8")), count))
                h = _sha.sha256()
                read = 0
                with open(full, "rb") as f:
                    while True:
                        block = f.read(_CHUNK)
                        if not block: break
                        read += len(block)
                        if read > count: raise ValueError("file changed while reading")
                        h.update(block)
                        print("C\t" + _h(block))
                if read != count: raise ValueError("file truncated while reading")
                print("H\t" + _h(h.digest()))
                total += read
            else:
                raise ValueError("unsupported filesystem entry type")
    print("X\t%d\t%d\t%d" % (files, dirs, total))

# The host supplies ROOT as a Python string constant in a RAM-only raw-REPL
# namespace. Importing this module for offline unit tests does not export.
if "ROOT" in globals():
    export(ROOT)
