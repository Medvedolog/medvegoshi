#!/usr/bin/env python3
"""Real Python CAPB brain.bin/brain.bak compatibility + C crash tests.

Uses the ORIGINAL companion.pl a c a/Cerebro writer to create 52,402-byte
snapshots, checks the production C11 codec is byte-for-byte identical,
then tests the actual production portable C file store and ESP-IDF
authorization barrier against a temporary Linux directory. There is
no serial port, flash, mounted ESP32 or user save touched.
"""
import ctypes as ct
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from companion import actions as A, config as Config, placa  # noqa: E402
from companion.cerebro import Cerebro  # noqa: E402

U8 = ct.c_uint8
U16 = ct.c_uint16
U32 = ct.c_uint32
I16 = ct.c_int16
I32 = ct.c_int32
SIZE = ct.c_size_t
PU8 = ct.POINTER(U8)
PCHAR = ct.c_char_p
WIRE = 52402
MAIN = 2
BACKUP = 3
CORRUPT = 4
IO_ERROR = 0


class Header(ct.Structure):
    _fields_ = [
        ("seed", U32), ("age_seconds", U32),
        ("saved_second", U32), ("ticks", U32),
        ("sleeping", ct.c_bool), ("affection_ever_60", ct.c_bool),
    ]


class View(ct.Structure):
    _fields_ = [
        ("header", Header),
        ("blocks", PU8 * 8),
        ("sizes", U32 * 8),
    ]


def buffer(data=None):
    if data is None:
        return (U8 * WIRE)()
    return (U8 * len(data)).from_buffer_copy(data)


def compile_native(tempdir, installation_root):
    root_path = str(installation_root / "brains")
    # Absolute test filesystem root, never the live /data/brains path.
    test_wrapper = tempdir / "fake_storage.c"
    test_wrapper.write_text(
        '#include <stdbool.h>\n'
        'static bool fresh, mounted;\n'
        'void test_set_storage(bool a, bool b) '
        '{fresh=a; mounted=b;}\n'
        'bool medve_storage_fresh_layout_valid(void) {return fresh;}\n'
        'bool medve_storage_is_mounted(void) {return mounted;}\n',
        encoding="ascii",
    )
    out = tempdir / "brain_storage_test.so"
    component = ROOT / "native/components/snn_core"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared", "-I", str(component),
            "-I", str(ROOT / "native/main"),
            f'-DMEDVE_BRAIN_ROOT="{root_path}"',
            str(component / "brain_codec.c"),
            str(component / "brain_store.c"),
            str(ROOT / "native/main/snn_brain_adapter.c"),
            str(test_wrapper), "-o", str(out),
        ], check=True
    )
    lib = ct.CDLL(str(out))
    lib.medve_brain_decode.argtypes = [PU8, SIZE, ct.POINTER(View)]
    lib.medve_brain_decode.restype = ct.c_bool
    lib.medve_brain_encode.argtypes = [ct.POINTER(View), PU8, SIZE]
    lib.medve_brain_encode.restype = SIZE
    lib.medve_brain_crc32.argtypes = [PU8, SIZE]
    lib.medve_brain_crc32.restype = U32
    lib.medve_brain_read_i16.argtypes = [
        ct.POINTER(View), ct.c_int, SIZE, ct.POINTER(I16)]
    lib.medve_brain_read_i16.restype = ct.c_bool
    lib.medve_brain_read_i32.argtypes = [
        ct.POINTER(View), ct.c_int, SIZE, ct.POINTER(I32)]
    lib.medve_brain_read_i32.restype = ct.c_bool
    lib.medve_brain_store_load.argtypes = [
        PCHAR, ct.c_int, PU8, SIZE, PU8, SIZE]
    lib.medve_brain_store_load.restype = ct.c_int
    lib.medve_brain_store_save.argtypes = [
        PCHAR, ct.c_int, PU8, SIZE, PU8, SIZE]
    lib.medve_brain_store_save.restype = ct.c_bool
    lib.test_set_storage.argtypes = [ct.c_bool, ct.c_bool]
    lib.medve_native_brain_prepare.argtypes = [ct.c_bool]
    lib.medve_native_brain_prepare.restype = ct.c_bool
    lib.medve_native_brain_load.argtypes = [
        ct.c_int, PU8, SIZE, PU8, SIZE]
    lib.medve_native_brain_load.restype = ct.c_int
    lib.medve_native_brain_save.argtypes = [
        ct.c_int, ct.c_bool, PU8, SIZE, PU8, SIZE]
    lib.medve_native_brain_save.restype = ct.c_bool
    return lib


def actual_python_snapshots(base):
    assert A.N_ACOES == 100
    assert Config.N_IN == 107 and Config.N_HID == 96
    assert Config.N_EXC == 80 and Config.RELOGIO_BINS == 72
    original = base / "original"
    original.mkdir()
    cer = Cerebro(58201)
    assert placa.gravar(cer, 1784000123, str(original) + "/") == WIRE
    first = (original / "brain.bin").read_bytes()
    # Authentic second-generation state after learning a little.
    cer.rede.w_ih[8] += 16
    cer.rede.w_ho[20] += 7
    cer.rede.th_h[3] += 30
    cer.relogio.w[71] = -155
    cer.drives.d[0] += 10
    cer.vezes[4] = 3
    assert placa.gravar(cer, 1784000555, str(original) + "/") == WIRE
    second = (original / "brain.bin").read_bytes()
    assert (original / "brain.bak").read_bytes() == first
    assert first != second
    return cer, first, second


def expected_lengths():
    return (107*96*2, 80*100*2, 96*4, 72*100*2, 7*2, 100*2,
            100*4, 100*4)


def test_codec(lib, cer, first, second):
    py = buffer(second)
    view = View()
    view.header.seed = 123456789
    assert lib.medve_brain_decode(py, WIRE, ct.byref(view))
    assert view.header.seed == cer.semente
    assert view.header.saved_second == 1784000555
    assert view.header.age_seconds == cer.idade_s
    assert list(view.sizes) == list(expected_lengths())
    out = buffer()
    assert lib.medve_brain_encode(ct.byref(view), out, WIRE) == WIRE
    assert bytes(out) == second  # byte-for-byte original Python file!
    assert lib.medve_brain_crc32(py, WIRE - 4) == zlib.crc32(second[:-4])

    w = I16()
    assert lib.medve_brain_read_i16(ct.byref(view), 0, 8, ct.byref(w))
    assert w.value == cer.rede.w_ih[8]
    assert lib.medve_brain_read_i16(ct.byref(view), 1, 20, ct.byref(w))
    assert w.value == cer.rede.w_ho[20]
    assert lib.medve_brain_read_i16(ct.byref(view), 3, 71, ct.byref(w))
    assert w.value == cer.relogio.w[71]
    threshold = I32()
    assert lib.medve_brain_read_i32(
        ct.byref(view), 2, 3, ct.byref(threshold))
    assert threshold.value == cer.rede.th_h[3]
    assert not lib.medve_brain_read_i32(
        ct.byref(view), 0, 3, ct.byref(threshold))
    assert not lib.medve_brain_read_i16(
        ct.byref(view), 0, 107*96, ct.byref(w))

    def invalid(payload, label):
        mutated = buffer(payload)
        sentinel = View()
        sentinel.header.seed = 0xDEADBEEF
        assert not lib.medve_brain_decode(
            mutated, len(payload), ct.byref(sentinel)), label
        assert sentinel.header.seed == 0xDEADBEEF, label

    invalid(first[:-1], "truncation")
    invalid(first + b"x", "extra trailing data")
    invalid(first[:70] + b"!" + first[71:], "broken CRC")
    for pos, byte_value in ((4, 2), (22, 3), (23, 3)):
        raw = bytearray(first)
        raw[pos] = byte_value
        raw[-4:] = struct.pack("<I", zlib.crc32(raw[:-4]))
        invalid(raw, f"invalid version/flag at {pos}")
    invalid(bytes(bytearray(first[:24]) +
                  b"\x00\x00\x00\x00" + first[28:]), "length corruption")
    raw = bytearray(first)
    raw[24:28] = struct.pack("<I", expected_lengths()[0] - 2)
    raw[-4:] = struct.pack("<I", zlib.crc32(raw[:-4]))
    invalid(raw, "valid CRC but wrong original block dimensions")

    return py


def test_store(lib, root, py, first, second):
    root.mkdir()
    for pet in ("pip", "ryska"):
        (root / pet).mkdir()
    dest, scratch = buffer(), buffer()
    before = bytes(dest)
    encoded_first, encoded_second = buffer(first), buffer(second)
    rootb = str(root).encode("utf-8")
    assert lib.medve_brain_store_load(
        rootb, 0, dest, WIRE, scratch, WIRE) == 1
    assert bytes(dest) == before
    assert lib.medve_brain_store_save(
        rootb, 0, encoded_first, WIRE, scratch, WIRE)
    assert (root / "pip" / "brain.bin").read_bytes() == first
    assert not (root / "ryska" / "brain.bin").exists()
    assert lib.medve_brain_store_load(
        rootb, 0, dest, WIRE, scratch, WIRE) == MAIN
    assert bytes(dest) == first
    assert lib.medve_brain_store_save(
        rootb, 0, encoded_second, WIRE, scratch, WIRE)
    assert (root / "pip" / "brain.bin").read_bytes() == second
    assert (root / "pip" / "brain.bak").read_bytes() == first
    assert lib.medve_brain_store_save(
        rootb, 1, encoded_first, WIRE, scratch, WIRE)
    assert lib.medve_brain_store_load(
        rootb, 1, dest, WIRE, scratch, WIRE) == MAIN
    assert bytes(dest) == first

    # Import/roundtrip checked through ORIGINAL companion.pl a c a.
    restored = placa.carregar(str(root / "pip") + "/")
    assert restored and restored[0].semente == 58201
    assert restored[0].rede.w_ih[8] == 16 + restored[0].rede.w_ih0[8]
    assert restored[0].rede.th_h[3] >= 1000

    # Files left by a power cut before final rename are never loaded.
    (root / "ryska" / "brain.tmp").write_bytes(second[:110])
    (root / "ryska" / "brain.bak.tmp").write_bytes(b"partial")
    assert lib.medve_brain_store_load(
        rootb, 1, dest, WIRE, scratch, WIRE) == MAIN
    assert bytes(dest) == first

    # Main file damage -> immutable fallback to previously valid backup.
    broken = bytearray(second)
    broken[400] ^= 0x40
    (root / "pip" / "brain.bin").write_bytes(broken)
    assert lib.medve_brain_store_load(
        rootb, 0, dest, WIRE, scratch, WIRE) == BACKUP
    assert bytes(dest) == first
    assert not lib.medve_brain_store_save(
        rootb, 0, encoded_second, WIRE, scratch, WIRE)
    assert (root / "pip" / "brain.bin").read_bytes() == broken
    assert (root / "pip" / "brain.bak").read_bytes() == first

    # Fail closed if orphaned backup is the only viable copy.
    (root / "pip" / "brain.bin").unlink()
    assert not lib.medve_brain_store_save(
        rootb, 0, encoded_second, WIRE, scratch, WIRE)
    assert lib.medve_brain_store_load(
        rootb, 0, dest, WIRE, scratch, WIRE) == BACKUP
    assert bytes(dest) == first

    # Ryska's independent copy survives every Pip incident.
    assert lib.medve_brain_store_load(
        rootb, 1, dest, WIRE, scratch, WIRE) == MAIN
    assert bytes(dest) == first


def test_native_adapter(lib, installation_root, original):
    (installation_root / "native").mkdir(parents=True)
    a, scratch = buffer(), buffer()
    blob = buffer(original)
    lib.test_set_storage(False, False)
    assert not lib.medve_native_brain_prepare(True)
    assert lib.medve_native_brain_load(0, a, WIRE, scratch, WIRE) == IO_ERROR
    assert not lib.medve_native_brain_save(
        0, True, blob, WIRE, scratch, WIRE)
    lib.test_set_storage(True, False)
    assert not lib.medve_native_brain_prepare(True)
    lib.test_set_storage(True, True)
    assert not lib.medve_native_brain_prepare(False)
    assert lib.medve_native_brain_prepare(True)
    assert lib.medve_native_brain_prepare(True)  # idempotent, no erase
    assert not lib.medve_native_brain_save(
        0, False, blob, WIRE, scratch, WIRE)
    assert lib.medve_native_brain_save(
        0, True, blob, WIRE, scratch, WIRE)
    assert lib.medve_native_brain_load(
        0, a, WIRE, scratch, WIRE) == MAIN
    assert bytes(a) == original
    lib.test_set_storage(False, True)
    assert not lib.medve_native_brain_save(
        1, True, blob, WIRE, scratch, WIRE)
    assert lib.medve_native_brain_load(
        0, a, WIRE, scratch, WIRE) == IO_ERROR


def main():
    with tempfile.TemporaryDirectory(prefix="medve-brain-") as raw:
        tmp = Path(raw)
        c = compile_native(tmp, tmp / "install")
        cer, first, second = actual_python_snapshots(tmp)
        py = test_codec(c, cer, first, second)
        test_store(c, tmp / "saves", py, first, second)
        test_native_adapter(c, tmp / "install", first)
    print(
        "OK: original Python CAPB v1 == native C (52,402 bytes); "
        "separate Pip/Ryska brains, CRC, backup recovery, torn writes, "
        "fail-closed legacy profile and explicit user authorization"
    )


if __name__ == "__main__":
    main()
