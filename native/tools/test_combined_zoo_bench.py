#!/usr/bin/env python3
"""Exercise the combined bench safety contract without a serial device."""
import hashlib
from pathlib import Path
import struct
import tempfile

from package_combined_zoo_bench import package
from verify_partition_binary import FRESH_EXPECTED, EXPECTED


def table(parts):
    return b"".join(struct.pack("<HBBII16sI", 0x50AA, kind, subtype, offset, length,
                                name.encode("ascii"), 0)
                    for name, kind, subtype, offset, length in parts) + b"\xff" * 32


with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    image = bytearray(b"\xe9" + bytes(63))
    image[12] = 9  # ESP32-S3
    config = ('CONFIG_IDF_TARGET="esp32s3"\nCONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM=y\n'
              'CONFIG_MEDVE_NATIVE_ZOO_COMPANION=y\nCONFIG_MEDVE_NATIVE_PIP_AUDIO=y\n'
              'CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH=y\n')
    fresh = table(FRESH_EXPECTED)
    values = {"config": config.encode(), "app": bytes(image), "table": fresh, "reference": fresh}
    full_commit = "1234abcd" * 5

    def execute(mutations, out, commit=full_commit):
        for name, body in (values | mutations).items():
            (p / name).write_bytes(body)
        package(commit, *(p / field for field in values), out)

    out = p / "good"
    execute({}, out)
    assert {q.name for q in out.iterdir()} == {
        "medvegoshi_native.bin", "partition-table.reference.bin", "BUILD-PROFILE.txt",
        "READ-ME-FIRST.txt", "sdkconfig", "SHA256SUMS",
    }
    for line in (out / "SHA256SUMS").read_text().splitlines():
        digest, name = line.split()
        assert hashlib.sha256((out / name).read_bytes()).hexdigest() == digest
    assert (out / "BUILD-PROFILE.txt").read_text().splitlines()[-1] == "automatic_flash_allowed=false"
    assert (out / "partition-table.reference.bin").read_bytes() == fresh
    rejected = [
        {"config": (config + "CONFIG_MEDVE_NATIVE_MIC_LAB=y\n").encode()},
        {"config": (config + "CONFIG_MEDVE_NATIVE_SNN_LAB=y\n").encode()},
        {"config": (config + "CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=y\n").encode()},
        {"config": (config + "CONFIG_MEDVE_NATIVE_AUDIO_SMOKE=y\n").encode()},
        {"config": (config + "CONFIG_MEDVE_NATIVE_PIP_AUDIO=n\n").encode()},
        {"config": config.replace("CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH=y\n", "").encode()},
        {"config": config.replace("esp32s3", "esp32").encode()},
        {"table": table(EXPECTED), "reference": table(EXPECTED)},
        {"reference": fresh + b"\xff" * 32},
        {"app": bytes(64)},
        {"app": bytes(image[:12]) + bytes(52)},
        {"app": bytes(image) + bytes(0x300000)},
    ]
    for mutations in rejected:
        bad = p / "bad"
        try:
            execute(mutations, bad)
        except ValueError:
            assert not bad.exists()
        else:
            raise AssertionError("unsafe combined bench was accepted")
    try:
        execute({}, p / "bad", "abbrev123")
    except ValueError:
        pass
    else:
        raise AssertionError("abbreviated commit was accepted")
    print(f"Combined Zoo bench: exact profile and checksums; {len(rejected)+1} unsafe cases refused")
