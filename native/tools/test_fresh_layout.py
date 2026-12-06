#!/usr/bin/env python3
"""Fresh-profile layout and binary guard regression; no hardware access."""
from check_fresh_layout import validate
from verify_partition_binary import inspect, EXPECTED, FRESH_EXPECTED
import struct

assert len(validate()) == len(FRESH_EXPECTED)

def entry(row):
    name, typ, subtype, offset, size = row
    return struct.pack("<HBBII16sI",0x50AA,typ,subtype,offset,size,
                       name.encode().ljust(16,b"\0"),0)

def image(rows):
    return (b"".join(entry(x) for x in rows) + b"\xff"*4096)[:4096]

good = image(FRESH_EXPECTED)
assert inspect(good, FRESH_EXPECTED) == list(FRESH_EXPECTED)
for bad in (
    image(EXPECTED),
    image(FRESH_EXPECTED[:-1]),
    image(FRESH_EXPECTED[:-1]+(
        ("userdata",1,0x81,0x620000,0x9E0000),)),
    image(FRESH_EXPECTED[:-1]+(
        ("userdata",1,0x83,0x620000,0xA00000),)),
    image(FRESH_EXPECTED[:3]+(
        ("ota_0",0,0x10,0x20000,0x200000),)+FRESH_EXPECTED[4:]),
):
    try:
        inspect(bad,FRESH_EXPECTED)
    except ValueError:
        pass
    else:
        raise AssertionError("incorrect fresh partition table accepted")
print("OK: 5 unsafe fresh partition alterations rejected")
