#!/usr/bin/env python3
"""Static guard of proposed 16 MiB OTA + LittleFS fresh install profile.
The default/native compatible partition file must not change.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
CURRENT = ROOT / "partitions.csv"
FRESH = ROOT / "partition-proposals" / "native-16mb-fresh-ota-littlefs.csv"

def parse(path):
    parts = []
    for line in path.read_text().splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, typ, subtype, offset, size = [
            field.strip() for field in line.split(",")[:5]
        ]
        parts.append((name, typ, subtype, int(offset, 16), int(size, 16)))
    return parts

def validate():
    current = parse(CURRENT)
    assert [x[0] for x in current] == ["nvs","phy_init","factory","vfs"]
    assert current[-1][3:] == (0x200000, 0xE00000)
    p = parse(FRESH)
    assert p == [
        ("nvs", "data","nvs", 0x9000, 0x6000),
        ("otadata","data","ota",0xF000,0x2000),
        ("phy_init","data","phy",0x11000,0x1000),
        ("ota_0","app","ota_0",0x20000,0x300000),
        ("ota_1","app","ota_1",0x320000,0x300000),
        ("userdata","data","littlefs",0x620000,0x9E0000),
    ]
    assert sum(x[4] for x in p if x[1] == "app") == 0x600000
    assert p[-1][3] + p[-1][4] == 0x1000000
    for i, a in enumerate(p):
        _, typ, _, off, size = a
        assert size and off % (0x10000 if typ == "app" else 0x1000) == 0
        assert size % 0x1000 == 0
        assert off + size <= 0x1000000
        for b in p[i+1:]:
            assert off + size <= b[3] or b[3] + b[4] <= off
    print("OK: fresh 16 MiB 2x3 MiB OTA + 9.875 MiB LittleFS, legacy map unchanged")
    return p

if __name__ == "__main__":
    try: validate()
    except (ValueError, AssertionError, OSError) as exc:
        print("FRESH LAYOUT REJECTED:", str(exc), file=sys.stderr)
        sys.exit(1)
