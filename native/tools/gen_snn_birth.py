#!/usr/bin/env python3
"""Generate a source-exact, seed-specific MBI1 neural birth blueprint.

Must run with ORIGINAL companion/snn.py and config.py on a development
computer. It is not a substitute for brain.bin. Generation NEVER reads
or overwrites a user's MicroPython save. The output only contains the
initial (unlearned) weights, CSR recurrence and noise table for a seed.
"""
import argparse
from array import array
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from companion import actions as A, config as C, snn  # noqa: E402

FMT = "<4sHHIHHHHIII"
HEADER_BYTES = struct.calcsize(FMT)
assert HEADER_BYTES == 32
MAGIC = b"MBI1"


def pack16(values, signed=True):
    entries = list(values)
    fmt = ("h" if signed else "H")
    assert all((-32768 <= n <= 32767) if signed else
               (0 <= n <= 65535) for n in entries)
    return struct.pack("<" + str(len(entries)) + fmt, *entries)


def encode(seed):
    if not 1 <= seed <= 65535:
        raise ValueError("Original semente_nova range is 1..65535")
    assert (C.N_IN, C.N_HID, C.N_EXC, A.N_ACOES) == (
        107, 96, 80, 100
    )
    network = snn.Rede(A.N_ACOES, seed)
    edges = len(network.hh_pos)
    assert len(network.w_ih0) == 107*96
    assert len(network.w_ho0) == 80*100
    assert len(network.hh_ini) == 97
    assert len(network.hh_pos) == len(network.hh_w)
    assert len(network._rtab) == 1024
    assert edges <= 96*95
    assert network.hh_ini[0] == 0
    assert network.hh_ini[-1] == edges

    payload = b"".join((
        pack16(network.w_ih0),
        pack16(network.w_ho0),
        pack16(network.hh_ini, signed=False),
        pack16(network.hh_pos, signed=False),
        pack16(network.hh_w),
        pack16(network._rtab),
    ))
    total = HEADER_BYTES + len(payload) + 4
    header = struct.pack(
        FMT, MAGIC, 1, HEADER_BYTES, seed, C.N_IN, C.N_HID, C.N_EXC,
        A.N_ACOES, edges, total, 0
    )
    data = header + payload
    return data + struct.pack("<I", zlib.crc32(data))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--check", action="store_true",
                        help="compare file bytes without overwriting")
    args = parser.parse_args()
    expected = encode(args.seed)
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != expected:
            parser.exit(1, "Birth blueprint missing/differs from source\n")
    else:
        if args.output.exists():
            parser.error("Refusing to overwrite an existing file")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(expected)
    print(f"OK: source Rede(seed={args.seed}) blueprint "
          f"{len(expected)} bytes, CRC32 verified; "
          f"{'checked' if args.check else 'written'}")


if __name__ == "__main__":
    main()
