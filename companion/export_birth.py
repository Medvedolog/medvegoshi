# Optional, MANUAL, read-only exporter for an original live Companion.
#
# Run INSIDE THE SAME ORIGINAL MicroPython runtime that created/loaded
# the saved pet. CAPB brain.bin does NOT contain recurrent CSR topology.
# Do NOT infer it from CPython's random.seed: its RNG may differ from
# MicroPython. Export the actual in-memory Rede alongside a full backup.
#
# This helper never edits brain.bin/brain.bak, weights or the source game.
# It writes a new, seed-tagged MBI1 file using a staged .tmp sibling.
# Never called on import, boot, or by existing game code.
import os
import struct
from companion import actions as A, config as C
from companion.placa import _crc

_HEADER = '<4sHHIHHHHIII'
_HEADER_SIZE = struct.calcsize(_HEADER)
_CHUNK = 1024


def _exists(path):
    try:
        os.stat(path)
        return True
    except OSError as exc:
        code = getattr(exc, 'errno', None)
        if code is None and exc.args:
            code = exc.args[0]
        if code == 2:
            return False
        raise


def _save_part(stream, data, checksum):
    if stream.write(data) != len(data):
        raise OSError('birth: short write')
    return _crc(data, checksum)


def _save_arr(stream, arr, signed, crc):
    pattern = '<h' if signed else '<H'
    chunk = bytearray()
    for value in arr:
        chunk += struct.pack(pattern, value)
        if len(chunk) >= _CHUNK:
            crc = _save_part(stream, chunk, crc)
            chunk = bytearray()
    if chunk:
        crc = _save_part(stream, chunk, crc)
    return crc


def _verify_stage(path, expected_length):
    with open(path, 'rb') as stream:
        checksum = 0
        remaining = expected_length - 4
        while remaining:
            part = stream.read(min(_CHUNK, remaining))
            if not part:
                return False
            checksum = _crc(part, checksum)
            remaining -= len(part)
        tail = stream.read(4)
        return (len(tail) == 4 and
                struct.unpack('<I', tail)[0] == checksum and
                not stream.read(1))


def export_live(cer, output_path):
    """Export a new MBI1 birth blueprint from an actual live Cerebro.

    The caller must separately backup brain.bin AND its brain.bak.
    The existing live network and its learned synapses are not touched.
    w_ih0/w_ho0 are unlearned birth weights, hh_* are live unchanging
    recurrent CSR edges; the noise table reflects the actual live state.
    """
    if not output_path or not hasattr(cer, 'rede'):
        raise ValueError('Provide a live Cerebro and a new filename')
    r = cer.rede
    seed = cer.semente
    if not 1 <= seed <= 65535:
        raise ValueError('Unsupported seed')
    if (C.N_IN, C.N_HID, C.N_EXC, A.N_ACOES) != (107, 96, 80, 100):
        raise ValueError('Unsupported neural model')
    if (len(r.w_ih0) != 107 * 96 or
            len(r.w_ho0) != 80 * 100 or
            len(r.hh_ini) != 97 or
            len(r.hh_pos) != len(r.hh_w) or
            len(r._rtab) != 1024):
        raise ValueError('Unexpected neural array dimensions')
    edges = len(r.hh_pos)
    if (r.hh_ini[0] != 0 or r.hh_ini[-1] != edges or
            edges > 96 * 95 or
            any(r.hh_ini[i] > r.hh_ini[i + 1] for i in range(96)) or
            any(index >= 96 for index in r.hh_pos)):
        raise ValueError('Corrupt CSR recurrent topology')
    arrays = (
        (r.w_ih0, True), (r.w_ho0, True),
        (r.hh_ini, False), (r.hh_pos, False),
        (r.hh_w, True), (r._rtab, True),
    )
    length = _HEADER_SIZE + sum(len(a) * 2 for a, _ in arrays) + 4
    header = struct.pack(_HEADER, b'MBI1', 1, _HEADER_SIZE, seed,
                         107, 96, 80, 100, edges, length, 0)
    if _exists(output_path):
        raise OSError('birth: destination exists; overwrite refused')
    stage = output_path + '.tmp'
    if _exists(stage):
        raise OSError('birth: temporary filename exists; overwrite refused')

    with open(stage, 'wb') as stream:
        checksum = _save_part(stream, header, 0)
        for data, signed in arrays:
            checksum = _save_arr(stream, data, signed, checksum)
        tail = struct.pack('<I', checksum)
        if stream.write(tail) != 4:
            raise OSError('birth: CRC short write')
        stream.flush()
        if hasattr(os, 'fsync'):
            os.fsync(stream.fileno())
    if not _verify_stage(stage, length):
        raise OSError('birth: staged CRC verification failed')
    if _exists(output_path):
        raise OSError('birth: destination appeared; overwrite refused')
    os.rename(stage, output_path)
    return length
