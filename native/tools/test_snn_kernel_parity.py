#!/usr/bin/env python3
"""Differential tests: real companion.nucleo.py vs native/snn_kernel.c.

Compile the *production* portable C file to a temporary host shared
library and compare all ten kernels to the actual Python source on
reproducible, bounded neuron states. No fake hand-written C reference.
Does not initialize ESP-IDF, flash the board, save weights or alter pets.
"""
from array import array
import ctypes as ct
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from companion import config as C  # noqa: E402
from companion import nucleo as N  # noqa: E402


S = ct.c_size_t
I = ct.c_int32
H = ct.c_int16
UH = ct.c_uint16
B = ct.c_uint8
PI = ct.POINTER(I)
PH = ct.POINTER(H)
PUH = ct.POINTER(UH)
PB = ct.POINTER(B)
COUNT = 50
rng = random.Random(0xB34F0)


def arr(kind, numbers):
    result = array(kind, numbers)
    sizes = {"i": 4, "h": 2, "H": 2, "B": 1}
    assert result.itemsize == sizes[kind], (kind, result.itemsize)
    assert len(result) > 0
    return result


def ptr(source):
    kind = source.typecode
    type_ = {"i": I, "h": H, "H": UH, "B": B}[kind]
    return (type_ * len(source)).from_buffer(source)


def clone(source):
    return array(source.typecode, source)


def expected_config_values():
    text = (ROOT / "native/components/snn_core/snn_kernel.c").read_text(
        encoding="utf-8"
    )
    header = (ROOT / "native/components/snn_core/snn_kernel.h").read_text(
        encoding="utf-8"
    )
    lookup = {
        "SH_H": C.I_SCALE + C.W_FRAC,
        "TAU": C.TAU_SHIFT,
        "V_REST": C.V_REST,
        "V_RESET": C.V_RESET,
        "V_TH": C.V_TH,
        "REFRAC": C.REFRAC,
        "I_OUT_MUL": C.I_OUT_MUL,
        "LATERAL": C.LATERAL,
        "A_PLUS": C.A_PLUS,
        "A_MINUS": C.A_MINUS,
        "STDP_SHIFT": C.STDP_SHIFT,
        "ELIG_MUL": C.ELIG_MUL,
        "ELIG_SHIFT": C.ELIG_SHIFT,
    }
    for key, value in lookup.items():
        match = re.search(r"\b" + key + r"\s*=\s*(-?\d+)\b", text)
        assert match and int(match.group(1)) == value, (key, value)
    constants = {
        "MEDVE_SNN_N_IN": C.N_IN,
        "MEDVE_SNN_N_HID": C.N_HID,
        "MEDVE_SNN_N_EXC": C.N_EXC,
        "MEDVE_SNN_TICK_MS": C.TICK_MS,
        "MEDVE_SNN_TRACE_WINDOW": N.RECENTE,
    }
    for key, value in constants.items():
        match = re.search(r"\b" + key + r"\s*=\s*(\d+)\b", header)
        assert match and int(match.group(1)) == value, (key, value)
    assert C.W_MAX << C.W_FRAC == 4080
    assert C.N_IN == 107 and C.N_HID == 96 and C.N_EXC == 80


def library(directory):
    lib = directory / "libsnnkernel.so"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared", "-fno-strict-overflow",
            "-I", str(ROOT / "native/components/snn_core"),
            str(ROOT / "native/components/snn_core/snn_kernel.c"),
            "-o", str(lib),
        ], check=True
    )
    c = ct.CDLL(str(lib))
    specs = {
        "medve_snn_soma_ih": ([PI, PH, PUH, S, S], None),
        "medve_snn_oculta": ([PI, PI, PB, PI, PUH, PI, PH, PUH, S, I, S], S),
        "medve_snn_soma_ho": ([PI, PH, PUH, S, S, S], None),
        "medve_snn_saida": ([PI, PI, PB, PI, PUH, PH, PB, PH, PB, PUH,
                             S, I, I, S], S),
        "medve_snn_potenciar": ([PH, PUH, PUH, S, PUH, S, S], None),
        "medve_snn_deprimir": ([PH, PUH, S, PUH, PUH, S, S], None),
        "medve_snn_normalizar": ([PH, PI, S, S], None),
        "medve_snn_recentes": ([PI, S, I, I, PUH, PUH, PUH], S),
        "medve_snn_elig_sobe": ([PI, PUH, PUH, S, S, S], None),
        "medve_snn_decair_col": ([PI, S, S, S, I], I),
    }
    for name, (args, ret) in specs.items():
        fn = getattr(c, name)
        fn.argtypes = args
        fn.restype = ret
    return c


def matching(expected, actual, label):
    assert list(expected) == list(actual), (
        label, list(expected)[:20], list(actual)[:20]
    )


def test_dendrites(c):
    # Test masked/repeated input spikes, signed input weights and aggregation.
    for case in range(COUNT):
        ni, nh, no, ne = 17, 9, 6, 6
        weights = arr("h", [rng.randint(-300, 1800) for _ in range(ni * nh)])
        spikes = arr("H", [rng.randrange(ni) for _ in range(11)])
        a = arr("i", [55] * nh)
        b = clone(a)
        N.soma_ih(a, weights, spikes, len(spikes), nh)
        c.medve_snn_soma_ih(ptr(b), ptr(weights), ptr(spikes),
                             len(spikes), nh)
        matching(a, b, ("soma_ih", case))

        hidden_weights = arr("h", [rng.randint(-200, 300) for _ in
                                  range(ne * no)])
        hidden_spikes = arr("H", [rng.randrange(nh) for _ in range(13)])
        expected = arr("i", [150] * no)
        actual = clone(expected)
        N.soma_ho(expected, hidden_weights, hidden_spikes,
                  len(hidden_spikes), no, ne)
        c.medve_snn_soma_ho(ptr(actual), ptr(hidden_weights),
                             ptr(hidden_spikes), len(hidden_spikes), no, ne)
        matching(expected, actual, ("soma_ho", case))


def test_lif(c):
    for case in range(COUNT):
        nh, no = 23, 8
        currents = arr("i", [rng.randint(-8000, 90000) for _ in range(nh)])
        v = arr("i", [rng.randint(-300, 1350) for _ in range(nh)])
        ref = arr("B", [rng.randrange(3) for _ in range(nh)])
        th = arr("i", [rng.randint(600, 1250) for _ in range(nh)])
        cnt = arr("H", [rng.randrange(10) for _ in range(nh)])
        last = arr("i", [rng.randint(-20, 200) for _ in range(nh)])
        noise = arr("h", [rng.randint(-30, 30) for _ in range(1024)])
        out = arr("H", [65535] * nh)
        args = (v, ref, cnt, last, out)
        dup = tuple(clone(a) for a in args)
        rk, tick = rng.randint(0, 2047), rng.randint(10, 300)
        n_python = N.oculta(currents, v, ref, th, cnt, last, noise,
                            out, rk, tick, nh)
        n_native = c.medve_snn_oculta(
            ptr(currents), ptr(dup[0]), ptr(dup[1]), ptr(th),
            ptr(dup[2]), ptr(dup[3]), ptr(noise), ptr(dup[4]),
            rk, tick, nh
        )
        assert n_python == n_native, ("oculta/count", case)
        for expected, actual in zip(args, dup):
            matching(expected, actual, ("oculta", case))

        j = arr("i", [rng.randint(-250, 350) for _ in range(no)])
        v2 = arr("i", [rng.randint(-300, 1100) for _ in range(no)])
        ref2 = arr("B", [rng.randrange(3) for _ in range(no)])
        last2 = arr("i", [rng.randint(-20, 200) for _ in range(no)])
        count2 = arr("H", [rng.randrange(10) for _ in range(no)])
        direct = arr("h", [rng.randint(-250, 450) for _ in range(no)])
        mask = arr("B", [rng.randrange(2) for _ in range(no)])
        prior = arr("B", [rng.randrange(2) for _ in range(no)])
        out2 = arr("H", [65535] * no)
        args2 = (v2, ref2, last2, count2, out2)
        dup2 = tuple(clone(a) for a in args2)
        lat = rng.randint(0, 500)
        n_py = N.saida(j, v2, ref2, last2, count2, direct, mask, noise,
                       prior, out2, rk, tick, lat, no)
        n_c = c.medve_snn_saida(
            ptr(j), ptr(dup2[0]), ptr(dup2[1]), ptr(dup2[2]),
            ptr(dup2[3]), ptr(direct), ptr(mask), ptr(noise), ptr(prior),
            ptr(dup2[4]), rk, tick, lat, no
        )
        assert n_py == n_c, ("saida/count", case)
        for expected, actual in zip(args2, dup2):
            matching(expected, actual, ("saida", case))


def test_stdp(c):
    for case in range(COUNT):
        ni, nh = 21, 13
        weights = arr("h", [rng.randint(-50, 4080) for _ in range(ni * nh)])
        pre = arr("H", rng.sample(range(ni), 9))
        pre_trace = arr("H", [rng.randrange(256) for _ in pre])
        post = arr("H", rng.sample(range(nh), 7))
        expected, actual = clone(weights), clone(weights)
        N.potenciar(expected, pre, pre_trace, len(pre),
                    post, len(post), nh)
        c.medve_snn_potenciar(ptr(actual), ptr(pre), ptr(pre_trace),
                              len(pre), ptr(post), len(post), nh)
        matching(expected, actual, ("potenciar", case))

        weights = arr("h", [rng.randint(-50, 4080) for _ in range(ni * nh)])
        post_trace = arr("H", [rng.randrange(256) for _ in post])
        expected, actual = clone(weights), clone(weights)
        N.deprimir(expected, pre, len(pre), post, post_trace,
                   len(post), nh)
        c.medve_snn_deprimir(ptr(actual), ptr(pre), len(pre),
                             ptr(post), ptr(post_trace), len(post), nh)
        matching(expected, actual, ("deprimir", case))


def test_homeostasis(c):
    for case in range(COUNT):
        ni, nh = 14, 11
        # Both signed and nonnegative synapses, but narrow enough that
        # all Python array('h') assignments stay inside int16 limits.
        weights = arr("h", [rng.randint(-100, 1000)
                            for _ in range(ni * nh)])
        target = arr("i", [rng.randint(800, 7000) for _ in range(nh)])
        expected, actual = clone(weights), clone(weights)
        N.normalizar(expected, target, ni, nh)
        c.medve_snn_normalizar(ptr(actual), ptr(target), ni, nh)
        matching(expected, actual, ("normalizar", case))


def test_traces(c):
    from companion.snn import TRACO  # actual production trace curve
    for case in range(COUNT):
        now = rng.randint(100, 1000)
        last = arr("i", [now - rng.randint(-7, 45) for _ in range(24)])
        minimum = rng.choice((0, 1, 2))
        expected_indices = arr("H", [65535] * len(last))
        expected_traces = arr("H", [65535] * len(last))
        actual_indices = clone(expected_indices)
        actual_traces = clone(expected_traces)
        n_python = N.recentes(last, len(last), now, minimum, TRACO,
                              expected_indices, expected_traces)
        n_native = c.medve_snn_recentes(
            ptr(last), len(last), now, minimum, ptr(TRACO),
            ptr(actual_indices), ptr(actual_traces)
        )
        assert n_python == n_native, ("recentes/count", case)
        matching(expected_indices, actual_indices, ("recentes/indices", case))
        matching(expected_traces, actual_traces, ("recentes/traces", case))

        ne, no = 15, 7
        e = arr("i", [rng.randint(-20000, 20000)
                      for _ in range(ne * no)])
        indices = arr("H", rng.sample(range(ne), 8))
        traces = arr("H", [rng.randrange(256) for _ in indices])
        action = rng.randrange(no)
        expected, actual = clone(e), clone(e)
        N.elig_sobe(expected, indices, traces, len(indices), action, no)
        c.medve_snn_elig_sobe(ptr(actual), ptr(indices), ptr(traces),
                              len(indices), action, no)
        matching(expected, actual, ("elig_sobe", case))

        elapsed = [0, 1, 2, 16, 20, 21, 24][case % 7]
        expected, actual = clone(e), clone(e)
        alive_python = N.decair_col(expected, action, no, ne, elapsed)
        alive_native = c.medve_snn_decair_col(
            ptr(actual), action, no, ne, elapsed
        )
        assert alive_python == alive_native, ("decair/return", case)
        matching(expected, actual, ("decair_col", case))


def main():
    expected_config_values()
    with tempfile.TemporaryDirectory(prefix="medve-snn-") as workdir:
        c = library(Path(workdir))
        test_dendrites(c)
        test_lif(c)
        test_stdp(c)
        test_homeostasis(c)
        test_traces(c)
    print(
        "OK: 10 original SNN kernels equal C for "
        f"{COUNT} deterministic vectors per group "
        "(signed LIF, STDP, traces, eligibility, homeostasis)"
    )


if __name__ == "__main__":
    main()
