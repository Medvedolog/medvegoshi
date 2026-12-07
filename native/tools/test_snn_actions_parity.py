#!/usr/bin/env python3
"""Compare ORIGINAL companion.actions Acoes and compiled production C.

Every single one of the source's 100 action records and its DNF
preconditions must match; 800 deterministic randomized contexts
exercise each rule and the full mask/cooldown/energy/choice/lock state.
The C code has no MicroPython runtime on device.
"""
import ctypes as ct
from pathlib import Path
import random
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from companion import actions as A, config as Config  # noqa: E402

N = 100
I32 = ct.c_int32
U8 = ct.c_uint8
U16 = ct.c_uint16
I64 = ct.c_int64


class Info(ct.Structure):
    _fields_ = [
        ("name", ct.c_char_p),
        ("category", U8),
        ("sound", U8),
        ("energy_cost", U8),
        ("duration_seconds", I32),
        ("cooldown_seconds", I32),
    ]


class Context(ct.Structure):
    _fields_ = [("values", I32 * 64), ("present", U8 * 64)]


class State(ct.Structure):
    _fields_ = [
        ("last_started", I64 * N),
        ("lock_end", I64),
        ("current", U16),
    ]


def library(directory):
    include = ROOT / "native/components/snn_core"
    binary = directory / "action_policy.so"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared", "-I", str(include),
            str(include / "snn_actions.c"), "-o", str(binary),
        ], check=True
    )
    module = ct.CDLL(str(binary))
    module.medve_snn_action_count.restype = ct.c_size_t
    module.medve_snn_action_field_count.restype = ct.c_size_t
    module.medve_snn_action_field_name.argtypes = [ct.c_size_t]
    module.medve_snn_action_field_name.restype = ct.c_char_p
    module.medve_snn_action_info.argtypes = [ct.c_size_t, ct.POINTER(Info)]
    module.medve_snn_action_info.restype = ct.c_bool
    module.medve_snn_action_context_clear.argtypes = [ct.POINTER(Context)]
    module.medve_snn_action_context_set.argtypes = [
        ct.POINTER(Context), ct.c_char_p, I32
    ]
    module.medve_snn_action_context_set.restype = ct.c_bool
    module.medve_snn_action_possible.argtypes = [
        ct.c_size_t, ct.POINTER(Context)
    ]
    module.medve_snn_action_possible.restype = ct.c_bool
    module.medve_snn_action_state_init.argtypes = [ct.POINTER(State)]
    module.medve_snn_actions_available.argtypes = [
        ct.POINTER(State), ct.POINTER(Context), I64, ct.POINTER(U8)
    ]
    module.medve_snn_actions_available.restype = ct.c_bool
    module.medve_snn_actions_choose.argtypes = [
        ct.POINTER(U16), ct.POINTER(U8), ct.POINTER(I32)
    ]
    module.medve_snn_actions_choose.restype = ct.c_size_t
    module.medve_snn_actions_locked.argtypes = [ct.POINTER(State), I64]
    module.medve_snn_actions_locked.restype = ct.c_bool
    module.medve_snn_actions_execute.argtypes = [
        ct.POINTER(State), ct.c_size_t, I64, ct.POINTER(U8)
    ]
    module.medve_snn_actions_execute.restype = ct.c_bool
    module.medve_snn_actions_unlock.argtypes = [ct.POINTER(State)]
    return module


def check_catalog(lib):
    assert A.N_ACOES == N == lib.medve_snn_action_count()
    fields = {
        lib.medve_snn_action_field_name(i).decode("ascii")
        for i in range(lib.medve_snn_action_field_count())
    }
    source_fields = {
        term[0] for alts in A.PRECOND for conjunction in alts
        for term in conjunction
    }
    assert fields == source_fields
    assert len(fields) <= 64
    for i, original in enumerate(A.CATALOGO):
        info = Info()
        assert lib.medve_snn_action_info(i, ct.byref(info))
        assert (
            info.name.decode("ascii"), info.category,
            info.sound, info.energy_cost, info.duration_seconds,
            info.cooldown_seconds
        ) == (original[0], original[1], original[2], original[4],
              original[5], original[6]), (i, original, info)
    assert not lib.medve_snn_action_info(N, ct.byref(Info()))
    assert not lib.medve_snn_action_context_set(
        ct.byref(Context()), b"not_a_known_field", 1
    )
    return sorted(fields)


def make_context(lib, names, rng, round_idx):
    ctx, mapping = Context(), {}
    lib.medve_snn_action_context_clear(ct.byref(ctx))
    for index, name in enumerate(names):
        if (index + round_idx) % 7 == 0:
            continue  # Python default 0 when key is absent
        choice = [
            0, 0, 1, -1, 10, 20, 30, 40, 50, 60, 80, 100,
            -60, -35, -20, -5, 1800, 1900, 44000
        ]
        value = rng.choice(choice)
        if name == "energia" and round_idx % 9 == 0:
            value = rng.choice([0, 20, 39, 40, 41, 100])
        mapping[name] = value
        assert lib.medve_snn_action_context_set(
            ct.byref(ctx), name.encode("ascii"), value
        )
    return ctx, mapping


def check_random_conditions(lib, fields):
    rng = random.Random(0xB34A301)
    source, state = A.Acoes(), State()
    lib.medve_snn_action_state_init(ct.byref(state))
    assert state.current == source.atual
    assert state.lock_end == source.fim
    assert list(state.last_started) == source.ultima_vez
    choices, executions = 0, 0
    for round_idx in range(800):
        ctx, data = make_context(lib, fields, rng, round_idx)
        now = 12_345 + round_idx * 5
        for i in range(N):
            assert bool(lib.medve_snn_action_possible(i, ct.byref(ctx))) == A.pode(
                i, data
            ), ("possible", round_idx, i, data)
        mask_python = bytearray(N)
        source.disponiveis(data, now, mask_python)
        mask_native = (U8 * N)()
        assert lib.medve_snn_actions_available(
            ct.byref(state), ct.byref(ctx), now, mask_native
        )
        assert list(mask_native) == list(mask_python), ("mask", round_idx)
        spikes = [rng.randrange(11) for _ in range(N)]
        potential = [rng.randint(-2000, 1200) for _ in range(N)]
        if round_idx % 7 == 0:
            spikes = [rng.randrange(3) for _ in range(N)]
        if round_idx % 13 == 0:
            spikes = [4] * N  # exact tie-breaking by potential
        counts_array = (U16 * N)(*spikes)
        potential_array = (I32 * N)(*potential)
        want = source.escolher(counts_array, mask_python, potential_array)
        got = lib.medve_snn_actions_choose(
            counts_array, mask_native, potential_array
        )
        assert got == want, ("choose", round_idx, want, got)
        choices += 1
        assert lib.medve_snn_actions_locked(
            ct.byref(state), now
        ) == source.travada(now), ("lock", round_idx)
        if round_idx % 4 == 0:
            energy_cost = U8(255)
            action = int(got)
            py_cost = source.executar(action, now)
            assert lib.medve_snn_actions_execute(
                ct.byref(state), action, now, ct.byref(energy_cost)
            )
            assert energy_cost.value == py_cost
            executions += 1
            assert state.current == source.atual
            assert state.lock_end == source.fim
            assert list(state.last_started) == source.ultima_vez
            assert lib.medve_snn_actions_locked(
                ct.byref(state), now
            ) == source.travada(now)
        if round_idx % 31 == 0:
            source.destravar()
            lib.medve_snn_actions_unlock(ct.byref(state))
            assert state.lock_end == source.fim == 0

    # Refusals must leave state unchanged.
    before = bytes(state)
    cost = U8(255)
    assert not lib.medve_snn_actions_execute(
        ct.byref(state), N, 5000, ct.byref(cost)
    )
    assert bytes(state) == before and cost.value == 255
    assert not lib.medve_snn_actions_execute(
        ct.byref(state), 4, -1, ct.byref(cost)
    )
    assert bytes(state) == before
    assert choices == 800 and executions == 200


def main():
    source = ROOT / "native/tools/gen_snn_actions_catalog.py"
    subprocess.run([sys.executable, str(source)], check=True)
    subprocess.run([sys.executable, str(source), "--check"], check=True)
    with tempfile.TemporaryDirectory(prefix="medve-actions-") as workdir:
        lib = library(Path(workdir))
        fields = check_catalog(lib)
        check_random_conditions(lib, fields)
    print(
        f"OK: original 100-action catalogue, {len(fields)} condition fields, "
        "80,000 Python/C DNF checks, 800 masks and 800 exact choices, "
        "200 execution/cooldown/locking decisions"
    )


if __name__ == "__main__":
    main()
