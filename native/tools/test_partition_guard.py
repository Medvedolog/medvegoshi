#!/usr/bin/env python3
"""Offline regression: partition guard accepts legacy image, rejects native_store."""
from verify_partition_binary import inspect, EXPECTED
import struct

def record(name, typ, subtype, offset, size, flags=0):
    return struct.pack("<HBBII16sI", 0x50AA, typ, subtype, offset, size,
                       name.encode("ascii").ljust(16, b"\0"), flags)

def image(rows):
    records = b"".join(record(*row) for row in rows)
    return (records + b"\xff" * 4096)[:4096]

good = image(EXPECTED)
assert inspect(good) == list(EXPECTED)
for candidate in (
    image(EXPECTED + (("native_store", 1, 0x40, 0xfe0000, 0x20000),)),
    image(EXPECTED[:-1] + (("vfs", 1, 0x81, 0x200000, 0xDE0000),)),
    image(EXPECTED[:-1]),
    image(EXPECTED[:2] + (("factory", 0, 0, 0x10000, 0x1E0000),) + EXPECTED[3:]),
    image(EXPECTED[:2] + (("factory", 0, 0, 0x10000, 0x1F0000, 1),) + EXPECTED[3:]),
    good[:64] + b"BAD!" + good[68:],
):
    try:
        inspect(candidate)
    except ValueError:
        pass
    else:
        raise AssertionError("guard accepted a modified or unsafe table")
print("OK: 6 unsafe partition-table mutation cases rejected")
