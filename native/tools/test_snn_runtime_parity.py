#!/usr/bin/env python3
"""Real Python companion.snn.Rede.passo vs native C network tick.

Tests one-to-one preallocated network buffers, recurrent CSR impulses,
LIF refractory counters, the 1024-entry noise ring, one-tick old output
lateral inhibition, hidden/output spike lists and the timebase.

No fake Python model: this imports the ORIGINAL production Rede and
calls Rede.passo() against the actual native snn_runtime.c and
snn_kernel.c, compiled as a C11 shared library for Linux hosts.
"""
from array import array
import ctypes as ct
from pathlib import Path
import random
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from companion import config as Config  # noqa: E402
from companion import snn as SourceSNN  # noqa: E402

SIZE = ct.c_size_t
INT = ct.c_int32
U8 = ct.c_uint8
U16 = ct.c_uint16
S16 = ct.c_int16
PINT = ct.POINTER(INT)
PU8 = ct.POINTER(U8)
PU16 = ct.POINTER(U16)
PS16 = ct.POINTER(S16)

FIELDS = [
    ("outputs", SIZE),
    ("hh_edges", SIZE),
    ("tick", INT),
    ("weights_ih", PS16),
    ("weights_ho", PS16),
    ("hh_rows", PU16),
    ("hh_cols", PU16),
    ("hh_weights", PS16),
    ("voltage_h", PINT),
    ("voltage_o", PINT),
    ("refractory_h", PU8),
    ("refractory_o", PU8),
    ("threshold_h", PINT),
    ("count_h", PU16),
    ("count_o", PU16),
    ("last_input", PINT),
    ("last_hidden", PINT),
    ("last_output", PINT),
    ("direct", PS16),
    ("noise", PS16),
    ("current_h", PINT),
    ("current_o", PINT),
    ("spikes_h", PU16),
    ("spikes_o", PU16),
    ("prior_output_mask", PU8),
    ("hidden_count", SIZE),
    ("output_count", SIZE),
    ("noise_index", SIZE),
]


class NativeNet(ct.Structure):
    _fields_ = FIELDS


def pointer(buffer):
    if isinstance(buffer, bytearray):
        return (U8 * len(buffer)).from_buffer(buffer)
    assert isinstance(buffer, array), type(buffer)
    code = buffer.typecode
    cls = {"h": S16, "H": U16, "i": INT, "B": U8}[code]
    assert buffer.itemsize == ct.sizeof(cls), code
    assert len(buffer) > 0
    return (cls * len(buffer)).from_buffer(buffer)


def copied(buffer):
    if isinstance(buffer, bytearray):
        return bytearray(buffer)
    return array(buffer.typecode, buffer)


ORIGINAL = {
    "weights_ih": "w_ih", "weights_ho": "w_ho",
    "hh_rows": "hh_ini", "hh_cols": "hh_pos", "hh_weights": "hh_w",
    "voltage_h": "v_h", "voltage_o": "v_o",
    "refractory_h": "ref_h", "refractory_o": "ref_o",
    "threshold_h": "th_h", "count_h": "cnt_h",
    "count_o": "contagem", "last_input": "ult_in",
    "last_hidden": "ult_h", "last_output": "ult_o",
    "direct": "direto", "noise": "_rtab",
    "current_h": "_I", "current_o": "_J",
    "spikes_h": "_bh", "spikes_o": "_bo",
    "prior_output_mask": "_ant",
}
MUTABLE = (
    "voltage_h", "voltage_o", "refractory_h", "refractory_o",
    "count_h", "count_o", "last_input", "last_hidden", "last_output",
    "current_h", "current_o", "spikes_h", "spikes_o", "prior_output_mask",
)


def make_native(source):
    buffers = {field: copied(getattr(source, original))
               for field, original in ORIGINAL.items()}
    storage = {name: pointer(value) for name, value in buffers.items()}
    n = NativeNet(
        outputs=source.no,
        hh_edges=len(source.hh_pos),
        tick=source.t,
        hidden_count=len(source.spk_h),
        output_count=len(source.spk_o),
        noise_index=source._rk,
        **storage,
    )
    return n, buffers, storage


class FixedEncoder:
    def __init__(self, signals):
        self.signals = signals

    def spikes(self, output):
        for i, index in enumerate(self.signals):
            output[i] = index
        return len(self.signals)


def compile_c(directory):
    lib = directory / "snn_runtime.so"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared", "-I",
            str(ROOT / "native/components/snn_core"),
            str(ROOT / "native/components/snn_core/snn_kernel.c"),
            str(ROOT / "native/components/snn_core/snn_runtime.c"),
            "-o", str(lib),
        ], check=True
    )
    driver = ct.CDLL(str(lib))
    driver.medve_snn_runtime_validate.argtypes = [ct.POINTER(NativeNet)]
    driver.medve_snn_runtime_validate.restype = ct.c_bool
    driver.medve_snn_runtime_step.argtypes = [
        ct.POINTER(NativeNet), PU16, SIZE, PU8, U8
    ]
    driver.medve_snn_runtime_step.restype = ct.c_bool
    return driver


def assert_equal(expected, actual, label):
    if list(expected) != list(actual):
        first = next(i for i, (x, y) in enumerate(zip(expected, actual))
                     if x != y)
        raise AssertionError(
            f"{label} position {first}: expected={expected[first]} "
            f"actual={actual[first]}"
        )


def run_case(driver, seed, outputs, steps):
    rng = random.Random(0x5EED ^ seed)
    net = SourceSNN.Rede(outputs, seed)
    # Original direct-drive current is present in true runtime and can
    # actually activate output neurons, making prior-output inhibition
    # and masking observable on later ticks.
    for index in range(outputs):
        net.direto[index] = (index % 5) * 170
    cnet, buffers, owners = make_native(net)
    assert driver.medve_snn_runtime_validate(ct.byref(cnet))
    hidden_fired = output_fired = masked_ticks = 0

    # Incorrect caller-supplied input must be rejected before mutations.
    bad_index = array("H", [Config.N_IN])
    prior_tick = cnet.tick
    assert not driver.medve_snn_runtime_step(
        ct.byref(cnet), pointer(bad_index), 1,
        pointer(bytearray([1] * outputs)), 0
    )
    assert cnet.tick == prior_tick

    for tick in range(steps):
        how_many = (0, 3, 25, 65, 94, 40)[tick % 6]
        spikes = rng.sample(range(Config.N_IN), how_many)
        jitter = rng.randrange(16)
        mask = bytearray([1 if (tick + i) % 13 else 0
                          for i in range(outputs)])
        masked_ticks += sum(not v for v in mask)
        input_buffer = array("H", spikes)
        # Production Rede.passo() consumes only one getrandbits(4)
        # call. The fixed injector ensures identical stochastic input.
        with patch.object(SourceSNN.random, "getrandbits",
                          return_value=jitter) as mocked:
            net.passo(FixedEncoder(spikes), mask)
            mocked.assert_called_once_with(4)
        if input_buffer:
            source = pointer(input_buffer)
        else:
            source = None
        assert driver.medve_snn_runtime_step(
            ct.byref(cnet), source, len(input_buffer),
            pointer(mask), jitter
        ), (seed, tick)
        assert cnet.tick == net.t
        assert cnet.noise_index == net._rk
        assert cnet.hidden_count == len(net.spk_h)
        assert cnet.output_count == len(net.spk_o)
        assert_equal(net.spk_h, buffers["spikes_h"][:cnet.hidden_count],
                     ("hidden spikes", seed, tick))
        assert_equal(net.spk_o, buffers["spikes_o"][:cnet.output_count],
                     ("output spikes", seed, tick))
        assert_equal(spikes, net.spk_in[:net.n_in],
                     ("input spikes", seed, tick))
        for name in MUTABLE:
            assert_equal(getattr(net, ORIGINAL[name]), buffers[name],
                         (name, seed, tick))
        hidden_fired += cnet.hidden_count
        output_fired += cnet.output_count

    assert hidden_fired > 0, (seed, "test did not excite hidden neurons")
    assert output_fired > 0, (seed, "test did not exercise output spikes")
    assert masked_ticks > 0
    assert owners  # lifetime guard for all ctypes view buffers
    return hidden_fired, output_fired


def corrupt_csr_validation(driver):
    source = SourceSNN.Rede(6, 901)
    net, buffers, owners = make_native(source)
    assert driver.medve_snn_runtime_validate(ct.byref(net))
    original = buffers["hh_rows"][0]
    buffers["hh_rows"][0] = 4
    before = net.tick
    assert not driver.medve_snn_runtime_validate(ct.byref(net))
    assert not driver.medve_snn_runtime_step(
        ct.byref(net), None, 0, pointer(bytearray([1] * 6)), 1
    )
    assert net.tick == before
    buffers["hh_rows"][0] = original
    assert driver.medve_snn_runtime_validate(ct.byref(net))
    assert owners


def main():
    with tempfile.TemporaryDirectory(prefix="medve-snn-runtime-") as path:
        driver = compile_c(Path(path))
        hidden = output = 0
        for seed in (17, 81, 247):
            h, o = run_case(driver, seed, outputs=11, steps=120)
            hidden += h
            output += o
        corrupt_csr_validation(driver)
    print(
        f"OK: original Rede.passo Python == C runtime over 360 ticks; "
        f"{hidden} hidden + {output} output spikes, "
        "CSR delays, masks and noise ring parity"
    )


if __name__ == "__main__":
    main()
