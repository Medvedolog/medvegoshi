#!/usr/bin/env python3
"""Fast, offline invariants for the read-only 16 MiB flash backup auditor."""
from audit_legacy_flash import audit, FLASH_BYTES, TAIL_OFFSET, TAIL_BYTES
import hashlib

blank = bytes([0xff]) * FLASH_BYTES
result = audit(blank)
assert result["result"] == "TAIL_APPEARS_ERASED"
assert not result["migration_approved"]
assert result["tail_non_erased_bytes"] == 0
assert result["tail_sector_count"] == 32
assert result["sha256"] == hashlib.sha256(blank).hexdigest()

with_data = bytearray(blank)
with_data[TAIL_OFFSET] = 0
with_data[-1] = 7
with_data[0x300000] = 0
result = audit(with_data)
assert result["result"] == "TAIL_CONTAINS_DATA"
assert result["tail_non_erased_bytes"] == 2
assert len(result["tail_sectors_with_non_erased_bytes"]) == 2
assert not result["migration_approved"]

for invalid in (b"", blank[:-1], blank + b"x"):
    try:
        audit(invalid)
    except ValueError:
        pass
    else:
        raise AssertionError("invalid-size image was accepted")
print("OK: backup auditor rejects partial dumps, detects tail writes and never approves migration")
