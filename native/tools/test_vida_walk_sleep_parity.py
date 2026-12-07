#!/usr/bin/env python3
"""Compare the C walk/sleep slice against real vida.py and its archived schema."""
import math
import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile
from unittest.mock import patch

from freeze_vida_reference import reference, vida

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "native/components/zoo_core"
MOVES = {"": 0, "andar": 1, "bocejar": 2, "dormindo": 3}
EYES = {"normal": 0, "sono": 1, "fechados": 2}
MOUTHS = {"o": 0, "aberta": 1, "meia": 2, "sorriso": 3}
FIELDS = ("flip", "dy", "eyes", "mouth", "sx", "sy", "fx", "ms")
PHRASES = vida.FRASES["dormir"]


def expected(state, pose=None):
    """Match the C probe fields, preserving absence vs an empty pose FX."""
    pose = pose or {}
    lp = pose.get("lp") or {}
    move = state["move"] or {}
    return [
        MOVES[move.get("id", "")], MOVES[state["lastMove"]],
        int(state["asleep"]), int(state["goingSleep"]), state["x"],
        state["nextIdle"], state["awakeUntil"],
        move.get("t0"), move.get("dur"), move.get("x0"), move.get("x1"),
        MOVES[pose.get("move", "")], int(pose.get("asleep", False)),
        sum(1 << i for i, key in enumerate(FIELDS) if key in lp),
        lp.get("flip", 0), lp.get("dy", 0), lp.get("sx", 0), lp.get("sy", 0),
        EYES[lp.get("eyes", "normal")], MOUTHS[lp.get("mouth", "o")],
        int("lagrima" in lp.get("fx", ())), lp.get("ms", 0),
        -1 if pose.get("say") is None else PHRASES.index(pose["say"]),
    ]


def add(lines, wants, command, state, pose=None, draws=None):
    if draws is not None:
        command += " " + str(len(draws))
        command += "".join(f" {kind} {value!r}" for kind, value in draws)
    lines.append(command)
    wants.append(expected(state, pose))


def replay_goldens(lines, wants):
    traces = reference()["event_traces"]
    # Reconstruct the frozen direct-drive fixture (not the RNG-based trigger).
    for name in ("walk", "sleep"):
        rows = traces[name]
        start = rows[0]["clock_ms"]
        init = vida.nova("capi", start)
        add(lines, wants, f"I {start} 110", init)
        if name == "walk":
            source_move = rows[0]["state"]["move"]
            init["move"] = source_move
            add(lines, wants, f"R {start} {source_move['x1']} {source_move['dur']}", init)
        prior_idle = init["nextIdle"]
        for row in rows:
            state, pose, clock = row["state"], row["pose"], row["clock_ms"]
            draws = []
            if row["step"] == "yawn_start":
                draws.append(("c", PHRASES.index(pose["say"])))
            if prior_idle != state["nextIdle"]:
                # Golden JSON rounds deadlines to six places. The expanded
                # differential below instead injects the original exact draws.
                draws.append(("r", (state["nextIdle"] - clock - 1800) / 3000))
            add(lines, wants, f"S {clock} {int(name == 'sleep')}",
                state, pose, draws=draws)
            prior_idle = state["nextIdle"]


def replay_live(lines, wants, seed):
    rng = random.Random(seed)
    draws = []

    def unit():
        value = rng.random()
        draws.append(("r", value))
        return value

    def choose(values):
        assert values == PHRASES, values
        index = rng.randrange(len(values))
        draws.append(("c", index))
        return values[index]

    def step(state, at, sleep):
        draws.clear()
        pose = vida.passo(state, at, sleep, "dia")
        add(lines, wants, f"S {at} {int(sleep)}", state, pose, draws)

    with patch.object(vida.random, "random", unit), patch.object(vida.random, "choice", choose):
        start = 100000
        x = (35.0, 110.0, 220.0)[seed % 3]
        slow = seed % 2
        state = vida.nova("capi", start, x)
        add(lines, wants, f"I {start} {x}", state)
        state["lento"] = bool(slow)
        vida.tocar(state, start, "andar")
        add(lines, wants, f"W {start} {slow}", state, draws=draws)
        duration = state["move"]["dur"]
        for dt in (0, int(duration / 4), int(duration / 2), math.ceil(duration)):
            step(state, start + dt, False)
        assert state["move"] is None

        # Exact boundary poses and a second sleep cycle exercising choice
        # rejection from the source recent-phrase history.
        state = vida.nova("capi", start)
        add(lines, wants, f"I {start} 110", state)
        for dt in (0, 449, 450, 449 + 450, 2249, 2250,
                   2699, 2700, 2759, 2760, 2999, 3000, 3000, 3001):
            step(state, start + dt, True)
        assert state["asleep"]
        step(state, start + 3050, False)  # speech may animate the mouth again
        for dt in (6200, 9200, 9201, 11400):
            step(state, start + dt, True)
        assert state["asleep"] and state["bubble"] is None
        assert len(state["recent"]) == 2

        # The wake grace uses a strict greater-than test: do not yawn at
        # exactly awakeUntil. Request a stable quiet point without idle.
        state = vida.nova("capi", start)
        add(lines, wants, f"I {start} 110", state)
        vida.acordar(state, start)
        add(lines, wants, f"A {start}", state)
        # Preserve Python's nextIdle deadline by finishing a replayed walk
        # whose final pose is exactly the grace boundary.
        state["move"] = {"id": "andar", "t0": start, "dur": 60000,
                         "x0": 110.0, "x1": 150.0}
        add(lines, wants, f"R {start} 150 60000", state)
        step(state, start + 60000, True)
        assert not state["goingSleep"]
        step(state, start + 60001, True)
        assert state["goingSleep"]


def main():
    lines, wants = [], []
    replay_goldens(lines, wants)
    for seed in range(24):
        replay_live(lines, wants, seed)
    with tempfile.TemporaryDirectory(prefix="medve-vida-parity-") as raw:
        exe = Path(raw) / "probe"
        subprocess.run(
            [*shlex.split(os.environ.get("CC", "cc")), "-std=c11",
             "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(CORE),
             str(ROOT / "native/tests/test_vida_walk_sleep_probe.c"),
             str(CORE / "vida_walk_sleep.c"), "-lm", "-o", str(exe)], check=True,
        )
        output = subprocess.run(
            [str(exe)], input="\n".join(lines) + "\n", text=True,
            capture_output=True, check=True,
        ).stdout.splitlines()
    assert len(output) == len(wants), (len(output), len(wants))
    for row, (fields, want) in enumerate(zip(output, wants)):
        got = list(map(float, fields.split()))
        assert len(got) == len(want), (row, fields)
        for index, (actual, expected_value) in enumerate(zip(got, want)):
            if expected_value is not None:
                assert math.isclose(actual, expected_value, rel_tol=0.0, abs_tol=1.1e-6), (
                    f"row {row}: {lines[row]}; field {index}; C {actual!r}, "
                    f"Python {expected_value!r}"
                )
    print(f"OK: {len(wants)} C/Python walk/yawn/sleep rows with exact RNG call order")


if __name__ == "__main__":
    main()

