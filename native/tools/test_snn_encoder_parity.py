#!/usr/bin/env python3
"""C11 SNN encoder parity against the genuine companion.encoder.Codificador.

Test source-derived 107-element population, event burst state, weather,
optional inputs, temperature clamping and exact 8-bit draw order. Do not
substitute a hand-written Python model: this imports the original module.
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
from companion import clima, config, encoder  # noqa: E402

I32, U16, U8, U32 = ct.c_int32, ct.c_uint16, ct.c_uint8, ct.c_uint32
N = config.N_IN
DRAWS = ct.CFUNCTYPE(U8, ct.c_void_p)


class Senses(ct.Structure):
    _fields_ = [
        ("minute", I32), ("weekend", ct.c_bool),
        ("touch_region", I32), ("touch_type", I32),
        ("touches_60s", I32), ("seconds_no_touch", I32),
        ("movement", I32), ("orientation", I32),
        ("sound_level", I32), ("sound_event", I32),
        ("night", ct.c_bool), ("battery", I32), ("charging", ct.c_bool),
        ("other", I32), ("other_state", U32),
        ("novelty", I32), ("drives", I32 * 7),
        ("last_action", I32), ("response", I32), ("weather", I32),
        ("has_temperature", ct.c_bool), ("temperature_c", I32),
    ]


class NativeEncoder(ct.Structure):
    _fields_ = [
        ("activation", U16 * N),
        ("burst", U8 * N),
        ("max_probability", U16 * N),
    ]


def library(directory):
    filename = directory / "medve_encoder.so"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared",
            "-I", str(ROOT / "native/components/snn_core"),
            str(ROOT / "native/components/snn_core/snn_encoder.c"),
            "-o", str(filename),
        ], check=True
    )
    module = ct.CDLL(str(filename))
    module.medve_snn_encoder_init.argtypes = [ct.POINTER(NativeEncoder)]
    module.medve_snn_encoder_init.restype = None
    module.medve_snn_encoder_encode.argtypes = [
        ct.POINTER(NativeEncoder), ct.POINTER(Senses)
    ]
    module.medve_snn_encoder_encode.restype = ct.c_bool
    module.medve_snn_encoder_spikes.argtypes = [
        ct.POINTER(NativeEncoder), ct.POINTER(U16), ct.c_size_t,
        DRAWS, ct.c_void_p, ct.POINTER(ct.c_size_t),
    ]
    module.medve_snn_encoder_spikes.restype = ct.c_bool
    return module


def sample(rng, index):
    types = (None, "sol", "nublado", "neblina", "vento", "chuva",
             "neve", "tempestade")
    result = {
        "minuto": rng.choice([0, 1440, rng.randrange(1441)]),
        "fim_semana": bool(rng.randrange(2)),
        "toques_60s": rng.choice([0, 20, 35, rng.randrange(25)]),
        "sem_toque": rng.choice([0, 1, 60, 86400, rng.randrange(100000)]),
        "orient": rng.randint(0, 3),
        "som_nivel": rng.randint(-10, 110),
        "noite": bool(rng.randrange(2)),
        "bateria": rng.randint(0, 100),
        "carregando": bool(rng.randrange(2)),
        "outra": rng.randint(0, 3),
        "outra_estado": rng.randrange(128),
        "novidade": rng.randint(0, 105),
        "drives": [rng.randint(-10, 110) for _ in range(7)],
        "ultima": rng.randint(-2, 120),
        "tempo": types[index % len(types)],
        "graus": rng.choice([None, 5, 35, -8.7, 42.5, 17.9]),
    }
    for key, n in (("toque_reg", 4), ("toque_tipo", 4),
                   ("mov", 4), ("som_evento", 3), ("resposta", 3)):
        if index % 4:
            result[key] = rng.randrange(n)
    return result


def translate(s):
    weather = clima.indice(s.get("tempo"))
    return Senses(
        minute=s["minuto"],
        weekend=s["fim_semana"],
        touch_region=s.get("toque_reg", -1),
        touch_type=s.get("toque_tipo", -1),
        touches_60s=s["toques_60s"],
        seconds_no_touch=s["sem_toque"],
        movement=s.get("mov", -1),
        orientation=s["orient"],
        sound_level=s["som_nivel"],
        sound_event=s.get("som_evento", -1),
        night=s["noite"],
        battery=s["bateria"],
        charging=s["carregando"],
        other=s["outra"],
        other_state=s["outra_estado"],
        novelty=s["novidade"],
        drives=(I32 * 7)(*s["drives"]),
        last_action=s["ultima"],
        response=s.get("resposta", -1),
        weather=-1 if weather is None else weather,
        has_temperature=s["graus"] is not None,
        temperature_c=0 if s["graus"] is None else int(s["graus"]),
    )


def compare_arrays(source, target, label, scenario, tick):
    got = list(target)
    expected = list(source)
    if expected != got:
        differing = next(i for i, (a, b) in enumerate(zip(expected, got))
                         if a != b)
        raise AssertionError(
            f"{label} scenario={scenario} tick={tick} index={differing} "
            f"Python={expected[differing]} C={got[differing]}"
        )


def exercise(driver):
    assert N == 107
    assert tuple(name for name, _ in encoder.GRUPOS) == (
        "hora", "dia", "toque_reg", "toque_tipo", "toque_freq",
        "sem_toque", "mov", "orient", "som_nivel", "som_evento",
        "luz", "bateria", "outra", "outra_estado", "novidade",
        "drives", "ultima", "resposta", "clima", "temperatura",
    )
    assert sum(count for _, count in encoder.GRUPOS) == N
    assert encoder.BASE["temperatura"] == 104

    py = encoder.Codificador()
    native = NativeEncoder()
    driver.medve_snn_encoder_init(ct.byref(native))
    compare_arrays(py.ativ, native.activation, "init ativ", -1, 0)
    compare_arrays(py.rajada, native.burst, "init burst", -1, 0)
    compare_arrays(py.p_max, native.max_probability, "init max", -1, 0)

    rng = random.Random(0xE312AC)
    py_rng = random.Random(0x72A471)
    c_rng = random.Random(0x72A471)
    py_draws = c_draws = 0

    def draw8(_):
        nonlocal c_draws
        c_draws += 1
        return c_rng.getrandbits(8)

    rng_callback = DRAWS(draw8)

    for scenario in range(80):
        sample_input = sample(rng, scenario)
        senses = translate(sample_input)
        py.codificar(sample_input)
        assert driver.medve_snn_encoder_encode(
            ct.byref(native), ct.byref(senses)
        ), scenario
        compare_arrays(py.ativ, native.activation, "ativ", scenario, 0)
        compare_arrays(py.rajada, native.burst, "burst", scenario, 0)

        # Original hour group probability is mutable; exercise that too.
        if scenario % 9 == 0:
            probability = rng.choice((0, 12, 64, 128, 200))
            py.p_max[0] = probability
            native.max_probability[0] = probability

        # No re-encoding between ticks: original three-tick event bursts
        # decrement and continue to override population draws.
        for tick in range(7):
            py_out = array("H", [65535] * N)
            c_out = (U16 * N)(*([65535] * N))
            count = ct.c_size_t(0)
            def python_draw(bits):
                nonlocal py_draws
                assert bits == 8
                py_draws += 1
                return py_rng.getrandbits(bits)
            with patch.object(encoder.random, "getrandbits", python_draw):
                py_count = py.spikes(py_out)
            success = driver.medve_snn_encoder_spikes(
                ct.byref(native), c_out, N, rng_callback, None,
                ct.byref(count),
            )
            assert success
            assert count.value == py_count, (scenario, tick)
            compare_arrays(py_out, c_out, "spike indices", scenario, tick)
            compare_arrays(py.rajada, native.burst, "burst remaining",
                           scenario, tick)
            assert c_draws == py_draws, (scenario, tick, c_draws, py_draws)

    # Invalid event indices are rejected before modifying any bursts or
    # activations. Original Python would index into the wrong group.
    before_activations = list(native.activation)
    before_bursts = list(native.burst)
    bad = translate(sample(rng, 81))
    bad.touch_region = 50
    assert not driver.medve_snn_encoder_encode(
        ct.byref(native), ct.byref(bad)
    )
    assert list(native.activation) == before_activations
    assert list(native.burst) == before_bursts

    # Insufficient output buffer must not consume event bursts or RNG.
    too_small = (U16 * 1)(65535)
    count = ct.c_size_t(999)
    draw_before = c_draws
    assert not driver.medve_snn_encoder_spikes(
        ct.byref(native), too_small, 1, rng_callback, None,
        ct.byref(count)
    )
    assert list(native.burst) == before_bursts
    assert count.value == 999 and too_small[0] == 65535
    assert c_draws == draw_before
    return py_draws


def main():
    with tempfile.TemporaryDirectory(prefix="medve-snn-encoder-") as tmp:
        driver = library(Path(tmp))
        draws = exercise(driver)
    print(
        f"OK: original 107-input Codificador == native C, "
        f"80 readings x 7 ticks = 560 ticks, {draws} matching RNG draws "
        "and all event bursts"
    )


if __name__ == "__main__":
    main()
