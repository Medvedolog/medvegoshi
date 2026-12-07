#!/usr/bin/env python3
"""N0: freeze deterministic reference behavior from ORIGINAL Python vida.py.

This is SOURCE evidence for the later N3 native C state machine, not a
claim that C already has behavioral parity. No ESP32 or filesystem mutations.
CI archives both the machine-readable reference and its digest.
"""
import argparse
import hashlib
import json
import math
import random
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
import vida  # noqa: E402 -- deliberately exercise production Python


DURATIONS = {
    "andar": 4000, "olhar": 3600, "espreguicar": 3400,
    "bocejar": 3000, "dancar": 4200, "girar": 1800,
    "comemorar": 2600, "tropecar": 3400, "tremer": 3000,
    "cochilar": 4400, "espirrar": 2600, "soluco": 3200,
    "rir": 2600, "chorar": 3600, "susto": 1800,
    "tonto": 3600, "chegarPerto": 3200, "esconder": 4600,
    "cavar": 3400, "cheirarFlor": 3800, "cambalhota": 2400,
    "pular": 2460, "aterrissar": 700,
}
PROGRESS = (0.0, 0.125, 0.25, 0.5, 0.75, 0.9, 1.0)


def clean(value):
    """Fixed precision, stable field ordering, no non-finite goldens."""
    if isinstance(value, dict):
        return {k: clean(value[k]) for k in sorted(value)}
    if isinstance(value, (tuple, list)):
        return [clean(x) for x in value]
    if isinstance(value, float):
        if not math.isfinite(value):
            raise ValueError("Non-finite pose value")
        return round(value, 6)
    if value is None or isinstance(value, (str, bool, int)):
        return value
    raise TypeError("Unsupported golden field: " + repr(type(value)))


def record(label, state, now, sleep=False, period="dia"):
    out = vida.passo(state, now, sleep, period)
    return {
        "step": label,
        "clock_ms": now,
        "pose": clean(out),
        "state": clean({
            "move": state["move"], "x": state["x"],
            "asleep": state["asleep"], "goingSleep": state["goingSleep"],
            "awakeUntil": state["awakeUntil"],
            "lastTouch": state["lastTouch"], "nextIdle": state["nextIdle"],
            "lastMove": state["lastMove"],
        }),
    }


def reference():
    random.seed(240284)  # all random use is explicitly reproducible
    assert {name: data[0] for name, data in vida.MOVES.items()} == DURATIONS
    assert len(vida.MOVES) == 23
    assert vida.FEET == 205 and vida.IGNORADO_MS == 600000
    assert vida.ACORDA_MS == 60000
    assert (vida.periodo(4), vida.periodo(5), vida.periodo(8),
            vida.periodo(9), vida.periodo(17), vida.periodo(18)) == (
            "noite", "manha", "manha", "dia", "dia", "noite")
    assert vida.m_olhar(0.25, 900) == {
        "flip": -1, "dx": -2, "sx": 0.94, "mouth": "o"}
    assert vida.m_olhar(0.6, 2160) == {
        "flip": 1, "dx": 2, "sx": 0.94, "mouth": "o"}
    assert vida.m_pular(1.0, 2460) == {"eyes": "feliz"}
    assert vida.m_chorar(1.0, 3600) == {
        "eyes": "normal", "mouth": "triste", "dy": 0,
        "sy": 1, "fx": ()}

    motions = {}
    for name in sorted(vida.MOVES):
        duration, fn = vida.MOVES[name]
        # 'andar' is an explicit path through passo(), not a pose function.
        if fn is None:
            assert name == "andar"
            continue
        motions[name] = [
            {"u": u, "ms": round(u * duration),
             "pose": clean(fn(u, round(u * duration)))}
            for u in PROGRESS
        ]

    # Deterministic state-machine traces, not just independent poses.
    traces = {}
    t0 = 100000

    state = vida.nova("capi", t0, 110.0)
    assert state["nextIdle"] == t0 + 1500
    vida.tocar(state, t0, "pular", say="Прыг!")
    traces["jump"] = [
        record("start", state, t0),
        record("mid", state, t0 + 1230),
        record("end", state, t0 + 2460),
    ]
    assert state["move"] is None

    state = vida.nova("capi", t0)
    state["move"] = {
        "id": "andar", "t0": t0, "dur": 4000,
        "x0": 110.0, "x1": 150.0,
    }
    traces["walk"] = [
        record("start", state, t0),
        record("mid", state, t0 + 2000),
        record("end", state, t0 + 4000),
    ]
    assert state["x"] == 150.0

    state = vida.nova("capi", t0)
    traces["sleep"] = [
        record("yawn_start", state, t0, sleep=True),
        record("yawn_end", state, t0 + 3000, sleep=True),
        record("sleeping", state, t0 + 3001, sleep=True),
    ]
    assert state["asleep"] is True

    state = vida.nova("capi", t0)
    vida.falar(state, t0, "Привет!", "say")
    assert state["bubble"][3] - t0 == 5200
    vida.falar(state, t0, "!" * 40, "say")
    assert state["bubble"][3] - t0 == 6900
    vida.falar(state, t0, "Ах!", "shout")
    assert state["bubble"][3] - t0 == 2600
    traces["voice"] = {
        "shout": clean(state["bubble"]),
        "length_40_say_ms": 6900,
        "short_say_min_ms": 5200,
    }

    state = vida.nova("capi", t0)
    vida.pegar(state, t0, 120, 160)
    traces["grab"] = [
        record("lift", state, t0 + 100),
        record("hold", state, t0 + 300),
    ]
    vida.soltar(state, t0 + 400)
    traces["grab"].append(record("fall", state, t0 + 500))
    assert state["grab"] is None

    state = vida.nova("capi", t0)
    vida.barulho(state, t0)
    first = state["lastNoise"]
    vida.barulho(state, t0 + 500)
    assert state["lastNoise"] == first  # 1500ms debounce
    traces["sound"] = [
        {"noises": clean(state["noises"]), "move": clean(state["move"])},
        record("after_sound", state, t0 + 600),
    ]

    return {
        "source": "vida.py",
        "source_sha256": hashlib.sha256(
            (ROOT / "vida.py").read_bytes()).hexdigest(),
        "schema": "medve-original-vida-reference-v1",
        "board_execution": "NOT_TESTED",
        "sample_progress": PROGRESS,
        "durations_ms": DURATIONS,
        "periods_24h": [vida.periodo(h) for h in range(24)],
        "motion_poses": motions,
        "event_traces": traces,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    a = reference()
    b = reference()
    assert a == b, "Non-deterministic source golden replay"
    payload = (json.dumps(a, ensure_ascii=False, sort_keys=True,
                          separators=(",", ":"), allow_nan=False) + "\n").encode("utf-8")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(payload)
    digest = hashlib.sha256(payload).hexdigest()
    args.output.with_suffix(".sha256").write_text(
        digest + "  " + args.output.name + "\n", encoding="ascii")
    print("OK: 23 original Vida actions; 22 motion timelines; "
          "walking, sleep, jump, voice, hold/fall and noise goldens")
    print(f"Python original reference SHA256={digest}")


if __name__ == "__main__":
    main()
