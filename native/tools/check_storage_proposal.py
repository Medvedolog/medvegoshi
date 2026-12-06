"""Host-only invariant checks for the proposed 16 MiB ES3C28P map.

This script neither touches firmware partitions nor writes any flash.
"""
from pathlib import Path
import csv

root = Path(__file__).resolve().parents[2]
current = root / "native/partitions.csv"
proposed = root / "native/partition-proposals/native-16mb-post-migration.csv"

def entries(path):
    out = {}
    for line in path.read_text().splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, typ, subtype, offset, size = [x.strip() for x in line.split(",")[:5]]
        assert name not in out
        out[name] = (typ, subtype, int(offset, 16), int(size, 16))
    return out

legacy = entries(current)
new = entries(proposed)
assert set(legacy) == {"nvs", "phy_init", "factory", "vfs"}
assert set(new) == set(legacy) | {"native_store"}
for name in ("nvs", "phy_init", "factory"):
    assert legacy[name] == new[name]
assert legacy["vfs"] == ("data", "fat", 0x200000, 0xE00000)
assert new["vfs"] == ("data", "fat", 0x200000, 0xDE0000)
assert new["native_store"] == ("data", "0x40", 0xFE0000, 0x20000)
assert new["vfs"][2] + new["vfs"][3] == new["native_store"][2]
assert new["native_store"][2] + new["native_store"][3] == 0x1000000
for name, (_, _, offset, size) in new.items():
    assert size > 0 and offset % 0x1000 == 0 and size % 0x1000 == 0
for a, (_, _, aoff, asize) in new.items():
    for b, (_, _, boff, bsize) in new.items():
        if a != b:
            assert aoff + asize <= boff or boff + bsize <= aoff, (a, b)

# Deliberately assert that the existing (compiled) map has not been
# replaced by a "native_store" entry before migration approval.
assert "native_store" not in legacy
print("OK: proposed store reserves 128KiB of legacy VFS; active map unchanged")
