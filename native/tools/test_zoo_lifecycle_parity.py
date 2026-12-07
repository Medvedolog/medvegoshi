#!/usr/bin/env python3
"""Compare portable C adult Zoo lifecycle to actual main.py function bodies."""
import ast
import ctypes as C
import itertools
import math
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "native/components/zoo_core"
INVALID, EGG, JUVENILE, ADULT, ELDER, STAR = range(6)
UNKNOWN, DAY, NIGHT = range(3)
NONE, HATCH, GROW, AGE, DEPART, REBIRTH = range(6)
EVENTS = {"ovo": NONE, "filhote": HATCH, "adulto": GROW, "idoso": AGE, "estrela": DEPART}
STAGES = dict(zip(EVENTS, range(1, 6)))

class Life(C.Structure):
    _fields_ = [("age", C.c_double), ("days", C.c_uint), ("departed", C.c_bool)]

class Plan(C.Structure):
    _fields_ = [("due", C.c_bool), ("minutes", C.c_uint)]

def noop(*_, **_kw):
    pass

def source_functions():
    names = {"PET_PADRAO", "DIA_MIN", "DIAS_OVO", "DIAS_FILHOTE", "DIAS_IDOSO",
             "VIDA_TOTAL", "VIDA_ADULTO", "OVO_MINUTOS", "FATOR_OVO", "AQUECER_SEG",
             "AQUECER_MIN", "DORME", "ACORDA"}
    funcs = {"fase_vida", "fim_da_vida", "envelhecer", "preparar_ovo", "novo_ovo",
             "recuperar_tempo_desligado", "hora_de_dormir", "pressionar"}
    tree = ast.parse((ROOT / "main.py").read_text(encoding="utf-8"))
    nodes = []
    for node in tree.body:
        if isinstance(node, ast.Assign) and names & {
                x.id for t in node.targets for x in ast.walk(t) if isinstance(x, ast.Name)}:
            nodes.append(node)
        if isinstance(node, ast.FunctionDef) and node.name in funcs:
            nodes.append(node)
    env = {}
    exec(compile(ast.Module(body=nodes, type_ignores=[]), "main.py", "exec"), env)
    env.update(cfg={"modo": "pet", "personagem": "capi"}, pip_life_nonstandard=lambda: False,
               L={"x": 110}, V=SimpleNamespace(nova=lambda *_: {"x": 110}, tocar=noop),
               vt=0, baloes=[], nome=lambda: "Капи", arquivo_pet=lambda x: x, salvar=noop,
               sistema=noop, falar=noop, som=SimpleNamespace(tocar=noop),
               iniciar_anim=noop, zoo_recovery=SimpleNamespace(RecoveryRequired=RuntimeError))
    return env

def configure(lib):
    p, e = C.POINTER(Life), C.POINTER(C.c_int)
    signatures = {
        "init": ([p, C.c_uint], C.c_bool),
        "stage": ([p], C.c_int),
        "clock_from_hour": ([C.c_double, e], C.c_bool),
        "advance": ([p, C.c_uint32, C.c_double, C.c_int, e], C.c_bool),
        "warm_egg": ([p], C.c_bool),
        "prepare_rebirth": ([p, C.c_int, C.c_bool, C.c_uint, p], C.c_bool),
        "recover_offline": ([p, C.c_uint64, C.c_uint64, C.c_bool, C.POINTER(Plan)], C.c_bool),
    }
    api = SimpleNamespace()
    for name, (args, ret) in signatures.items():
        fn = getattr(lib, "medve_zoo_life_" + name)
        fn.argtypes, fn.restype = args, ret
        setattr(api, name, fn)
    return api

def check(lib):
    api = configure(lib)
    env = source_functions()
    ref = C.byref

    def init(age=0, days=15, dead=False):
        env["pet"] = dict(env["PET_PADRAO"], idade_min=age, vida_adulto=days, morto=dead)
        return Life(age, days, dead)

    def match(state):
        p = env["pet"]
        assert math.isclose(state.age, p["idade_min"], rel_tol=0, abs_tol=1e-10)
        assert state.days == p["vida_adulto"] and state.departed == p["morto"]
        assert api.stage(ref(state)) == STAGES[env["fase_vida"]()]

    def advance(state, elapsed, scale, h):
        env.update(fator_tempo=lambda: scale, hora_atual=lambda: h)
        clock, event = C.c_int(-1), C.c_int(-1)
        assert api.clock_from_hour(h, ref(clock))
        assert clock.value == (NIGHT if env["hora_de_dormir"](h) else DAY)
        stage = env["fase_vida"]()
        env["envelhecer"](elapsed)
        after = env["fase_vida"]()
        assert api.advance(ref(state), elapsed, scale, clock.value, ref(event))
        assert event.value == (EVENTS[after] if after != stage else NONE)
        match(state)

    state = init()
    assert api.init(ref(state), 15)
    for i in range(10):
        advance(state, 60000, 144, 12)
        assert api.stage(ref(state)) == (EGG if i<9 else JUVENILE)
    rounds = 0
    for days in range(15, 33):
        adult = (4 + days) * 1440
        end = adult + 5 * 1440
        for age, hour, scale in itertools.product(
                (1439.95, 5759.95, adult-.05, end-.05, end+7),
                (0, 5.999, 6, 21.999, 22, 23.999), (1, 48, 96, 144)):
            advance(init(age, days), 1000, scale, hour)
            rounds += 1

    state = init(1410)
    env.update(menu_alvo=0, menu_borda=0, ultimo_toque=0,
               time=SimpleNamespace(ticks_diff=lambda a, b: a-b),
               dispensar_fala=lambda *_: False, d=SimpleNamespace(botao_pet=lambda *_: None))
    env["pressionar"](110, 180, 400)
    assert api.warm_egg(ref(state))
    match(state)
    assert api.stage(ref(state)) == JUVENILE and not api.warm_egg(ref(state))

    for age, saved, now in itertools.product((0, 1410, 2000, 35000),
            (0, 100000), (99999, 100001, 100061, 2000000)):
        state = init(age)
        ticks = []
        env.update(relogio=SimpleNamespace(epoch=lambda: now), noite_pet=lambda: False,
                   tick_pet=lambda *, offline: ticks.append(offline))
        env["pet"]["epoch"] = saved
        env["recuperar_tempo_desligado"]()
        plan = Plan()
        assert api.recover_offline(ref(state), saved, now, True, ref(plan))
        assert plan.due == bool(saved and now>saved)
        assert plan.minutes == len(ticks) and all(ticks)
        assert not state.departed
        match(state)

    state = init(24*1440+8, 15, False)
    event = C.c_int(-1)
    assert api.advance(ref(state), 5000, 1, UNKNOWN, ref(event))
    assert not state.departed and event.value == NONE
    assert api.advance(ref(state), 0, 1, NIGHT, ref(event))
    assert state.departed and event.value == DEPART
    assert api.advance(ref(state), 1, 1, DAY, ref(event)) and event.value == REBIRTH
    plan = Plan()
    old = bytes(state)
    assert api.recover_offline(ref(state), 1, 10**12, False, ref(plan))
    assert not plan.due and bytes(state) == old
    assert not api.advance(ref(state), 60001, 1, DAY, ref(event))
    assert bytes(state) == old and event.value == REBIRTH

    cand = Life(10, 15, False)
    assert not api.prepare_rebirth(ref(state), UNKNOWN, False, 32, ref(cand))
    assert api.prepare_rebirth(ref(state), DAY, False, 32, ref(cand))
    assert bytes(state) == old and api.stage(ref(cand)) == EGG

    env["pet"] = dict(env["PET_PADRAO"], idade_min=state.age, morto=True)
    env.update(relogio=SimpleNamespace(epoch=lambda: 0),
               random=SimpleNamespace(randint=lambda a, b: b),
               pet_slots=SimpleNamespace(save_pet=noop))
    assert env["novo_ovo"]()
    match(cand)
    assert api.prepare_rebirth(ref(cand), UNKNOWN, True, 15, ref(state))
    print(f"OK: {rounds} source lifecycle boundaries; egg, warmth, offline, clock/rebirth policy")

def main():
    with tempfile.TemporaryDirectory(prefix="medve-lifecycle-") as raw:
        so = Path(raw) / "lifecycle.so"
        cc = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run([*cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-fPIC", "-shared", str(CORE / "zoo_lifecycle.c"),
                        "-lm", "-o", str(so)], check=True)
        check(C.CDLL(str(so)))

if __name__ == "__main__":
    main()

