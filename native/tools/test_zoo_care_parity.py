#!/usr/bin/env python3
"""Compare C care against unmodified source functions from hardware-bound main.py."""
import ast
import ctypes as C
import itertools
import math
import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "native/components/zoo_core"
METERS = ("satiety", "happiness", "energy", "health")
FLAGS = ("sick", "asleep", "nap")
KEYS = ("fome", "alegria", "energia", "saude", "cocos", "doente", "dormindo", "cochilo")
ACTIONS = ("FEED", "AFFECTION", "BATH", "MEDICINE", "BODY_TOUCH")
INVALID, APPLIED, FULL, NOT_SICK, SLEEPING = range(5)
SPEECH = {"Доброй ночи!": 1, "Вздремну...": 2, "Доброе утро!": 4, "Я заболел...": 8}
RAND = C.CFUNCTYPE(C.c_double, C.c_void_p)


class State(C.Structure):
    _fields_ = ([(x, C.c_double) for x in METERS] + [("waste", C.c_uint8)]
                + [(x, C.c_bool) for x in FLAGS])


def source_functions():
    names = {
        "FOME_MIN", "ALEGRIA_MIN", "ENERGIA_MIN", "FOME_DORMINDO", "ENERGIA_DORMINDO",
        "CHANCE_COCO", "CHANCE_DOENCA", "COMER_FOME", "COMER_ENERGIA",
        "BRINCAR_ALEGRIA", "BRINCAR_CANSA", "BANHO_SAUDE", "BANHO_ENERGIA", "PET_PADRAO",
    }
    source = ast.parse((ROOT / "main.py").read_text(encoding="utf-8"))
    nodes = []
    for node in source.body:
        if isinstance(node, ast.Assign):
            targets = {t.id for target in node.targets for t in ast.walk(target)
                       if isinstance(t, ast.Name)}
            if targets & names:
                nodes.append(node)
        if isinstance(node, ast.FunctionDef) and node.name in ("lim", "tick_pet", "acao_pet", "soltar"):
            nodes.append(node)
    env = {}
    exec(compile(ast.Module(body=nodes, type_ignores=[]), "main.py", "exec"), env)
    return env


def compare(state, source):
    for (field, _), source_key in zip(State._fields_, KEYS):
        native = getattr(state, field)
        expected = source[source_key]
        if field in METERS:
            assert math.isclose(native, expected, rel_tol=0, abs_tol=1e-12), (
                field, native, expected)
        else:
            assert native == expected, (field, native, expected)


def noop(*_):
    pass


def check(lib):
    lib.medve_zoo_care_init.argtypes = [C.POINTER(State)]
    lib.medve_zoo_care_init.restype = None
    lib.medve_zoo_care_apply.argtypes = [C.POINTER(State), C.c_int, C.c_bool]
    lib.medve_zoo_care_apply.restype = C.c_int
    lib.medve_zoo_care_tick_minute.argtypes = [
        C.POINTER(State), C.c_bool, C.c_bool, RAND, C.c_void_p, C.POINTER(C.c_uint),
    ]
    lib.medve_zoo_care_tick_minute.restype = C.c_bool

    speak = []
    source = source_functions()
    source.update(
        cfg={"personagem": "capi"}, fase_vida=lambda: "adulto",
        pip_evento=lambda _: (False, None), pip_em_uso=lambda: False,
        iniciar_anim=noop, salvar=noop, arquivo_pet=lambda x: x,
        som=SimpleNamespace(tocar=noop), falar=speak.append,
        L={"grab": None}, V=SimpleNamespace(toque=noop), vt=100,
        vida_ativa=lambda: True, cerebro_ativo=lambda: False, cerebro_evento=noop,
    )
    start = State()
    lib.medve_zoo_care_init(C.byref(start))
    compare(start, source["PET_PADRAO"])

    common = [
        (80, 80, 80, 100, 0, False, False, False),
        (99.5, 96, 95, 98, 3, True, False, False),
        (99.499999, 99.5, 99.5, 96, 1, False, False, False),
        (0, 0, 0, 0, 3, True, True, True),
        (15.25, 30, 8.15, 15, 1, False, False, False),
        (15.249999, 30, 8.149999, 15, 1, False, False, False),
        (15.1, 20, 58.8, 14, 2, False, True, True),
        (14.99, 99.9, 58.79999, 14, 0, False, True, True),
        (100, 5, 99.9, 99.8, 0, False, True, False),
        (100, 5, 99.9, 99.8, 0, False, False, False),
    ]
    action_count = 0
    for values, action, sleeping in itertools.product(common, range(len(ACTIONS)), (False, True)):
        native = State(*values)
        p = dict(zip(KEYS, values))
        source.update(pet=p, dormindo=lambda: sleeping)
        if action == 4:
            source["toque_vida"] = [5, 5, True, False, 0]
            source["soltar"](250)
        else:
            source["acao_pet"](action)
        outcome = lib.medve_zoo_care_apply(C.byref(native), action, sleeping)
        expected = APPLIED
        if sleeping and action != 4:
            expected = SLEEPING
        elif action == 0 and values[0] >= 99.5:
            expected = FULL
        elif action == 3 and not values[5]:
            expected = NOT_SICK
        assert outcome == expected, (ACTIONS[action], sleeping, values)
        compare(native, p)
        action_count += 1

    def tick(native, p, night, offline, numbers):
        source_consumed = []
        native_consumed = []

        def next_value(consumed):
            value = numbers[len(consumed)]
            consumed.append(value)
            return value

        @RAND
        def native_draw(_):
            if len(native_consumed) >= len(numbers):
                return -1
            return next_value(native_consumed)

        source.update(pet=p, noite_pet=lambda: night,
                      random=SimpleNamespace(random=lambda: next_value(source_consumed)))
        speak.clear()
        source["tick_pet"](offline)
        events = C.c_uint(999)
        assert lib.medve_zoo_care_tick_minute(
            C.byref(native), night, offline, native_draw, None, C.byref(events))
        assert source_consumed == native_consumed
        assert events.value == sum(SPEECH[line] for line in speak), (speak, events.value)
        compare(native, p)

    tick_count = 0
    for values, night, offline, numbers in itertools.product(
            common, (False, True), (False, True),
            ((0, 0), (0.012, 0.015), (0.011999, 0.014999), (0.75, 0.9))):
        tick(State(*values), dict(zip(KEYS, values)), night, offline, numbers)
        tick_count += 1

    generator = random.Random(901)
    native = State()
    lib.medve_zoo_care_init(C.byref(native))
    p = source["PET_PADRAO"].copy()
    for minute in range(720):
        tick(native, p, 180 <= minute < 480, 300 <= minute < 360,
             (generator.random(), generator.random()))
        tick_count += 1

    native = State(15, 50, 20, 40, 1, False, False, False)
    snapshot = bytes(native)
    seen = []

    @RAND
    def fail_second(_):
        seen.append(None)
        return 0.0 if len(seen) == 1 else math.nan

    event = C.c_uint(99)
    assert not lib.medve_zoo_care_tick_minute(
        C.byref(native), False, False, fail_second, None, C.byref(event))
    assert len(seen) == 2 and bytes(native) == snapshot and event.value == 99
    assert lib.medve_zoo_care_apply(C.byref(native), 99, False) == INVALID
    assert bytes(native) == snapshot
    print(f"OK: {action_count} Zoo care actions and {tick_count} minute ticks match main.py")


def main():
    with tempfile.TemporaryDirectory(prefix="medve-zoo-care-") as raw:
        so = Path(raw) / "zoo_care.so"
        cc = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run(
            [*cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fPIC",
             "-shared", str(CORE / "zoo_care.c"), "-o", str(so)], check=True)
        check(C.CDLL(str(so)))


if __name__ == "__main__":
    main()

