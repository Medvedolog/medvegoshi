#!/usr/bin/env python3
"""Differential test: original companion.learn.Aprendizado vs portable C.

Exercises the *real* Python SNN and learning policy, the existing
production C network tick, and the new production C learning policy.
Compares complete synaptic weight arrays, eligibility, threshold,
spike-count, active columns, delayed marks and decay timing over
hundreds of consecutive deterministic ticks. No simulated Python
reimplementation and no flash writes.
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
sys.path.insert(0, str(ROOT / "native/tools"))
from companion import config as C  # noqa: E402
from companion import learn as OriginalLearn  # noqa: E402
from companion import snn as OriginalSNN  # noqa: E402
from test_snn_runtime_parity import (  # noqa: E402
    NativeNet, FixedEncoder, make_native, pointer, copied, assert_equal
)

I = ct.c_int32
U8 = ct.c_uint8
H = ct.c_int16
PU8 = ct.POINTER(U8)
PI = ct.POINTER(I)
PH = ct.POINTER(H)
PNet = ct.POINTER(NativeNet)


class NativeLearning(ct.Structure):
    _fields_ = [
        ("net", PNet),
        ("eligibility", PI),
        ("active_columns", PU8),
        ("weight_ih_birth", PH),
        ("weight_ho_birth", PH),
        ("target_sum_h", PI),
        ("output_floor", PH),
        ("marked_h", PU8),
        ("marked_actions", PU8),
        ("last_decay_tick", I),
    ]


def library(directory):
    dest = directory / "medve_learning.so"
    src = ROOT / "native/components/snn_core"
    subprocess.run(
        [
            "cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fPIC", "-shared", "-I", str(src),
            str(src / "snn_kernel.c"),
            str(src / "snn_runtime.c"),
            str(src / "snn_learning.c"),
            "-o", str(dest),
        ], check=True
    )
    driver = ct.CDLL(str(dest))
    driver.medve_snn_runtime_step.argtypes = [
        PNet, ct.POINTER(ct.c_uint16), ct.c_size_t, PU8, U8
    ]
    driver.medve_snn_runtime_step.restype = ct.c_bool
    driver.medve_snn_learning_valid.argtypes = [ct.POINTER(NativeLearning)]
    driver.medve_snn_learning_valid.restype = ct.c_bool
    for name in (
        "medve_snn_learning_decay",
        "medve_snn_learning_homeostasis",
        "medve_snn_learning_forget",
    ):
        fn = getattr(driver, name)
        fn.argtypes = [ct.POINTER(NativeLearning)]
        fn.restype = ct.c_bool

    driver.medve_snn_learning_step.argtypes = [
        ct.POINTER(NativeLearning), ct.POINTER(ct.c_uint16), ct.c_size_t
    ]
    driver.medve_snn_learning_step.restype = ct.c_bool
    driver.medve_snn_learning_reward.argtypes = [
        ct.POINTER(NativeLearning), ct.c_size_t, I, I
    ]
    driver.medve_snn_learning_reward.restype = ct.c_bool
    driver.medve_snn_learning_mark.argtypes = [
        ct.POINTER(NativeLearning), ct.c_size_t
    ]
    driver.medve_snn_learning_mark.restype = ct.c_bool
    driver.medve_snn_learning_delayed_reward.argtypes = [
        ct.POINTER(NativeLearning), ct.c_size_t, I, I
    ]
    driver.medve_snn_learning_delayed_reward.restype = ct.c_bool
    return driver


def bind_learning(net, python_learning, cnet):
    nout = net.no
    buffers = {
        "eligibility": copied(python_learning.e),
        "active_columns": bytearray(nout),
        "weight_ih_birth": copied(net.w_ih0),
        "weight_ho_birth": copied(net.w_ho0),
        "target_sum_h": copied(net.soma_h),
        "output_floor": array("h", python_learning.pisos),
        "marked_h": bytearray(nout * C.N_EXC),
        "marked_actions": bytearray(nout),
    }
    owners = {key: pointer(data) for key, data in buffers.items()}
    obj = NativeLearning(
        net=ct.pointer(cnet),
        last_decay_tick=python_learning.t_decai,
        **owners,
    )
    return obj, buffers, owners


def compare(py, net, cnet, buffers, index, label):
    assert cnet.tick == net.t, (label, index, "tick")
    assert_equal(net.w_ih, buffers["net_weights_ih"],
                 (label, index, "input weights"))
    assert_equal(net.w_ho, buffers["net_weights_ho"],
                 (label, index, "output weights"))
    assert_equal(py.e, buffers["eligibility"],
                 (label, index, "eligibility"))
    assert_equal(net.th_h, buffers["net_threshold_h"],
                 (label, index, "threshold"))
    assert_equal(net.cnt_h, buffers["net_count_h"],
                 (label, index, "spike counts"))
    assert_equal(
        [int(i in py.ativas) for i in range(net.no)],
        buffers["active_columns"], (label, index, "active columns")
    )
    assert_equal(
        [int(i in py.marcas) for i in range(net.no)],
        buffers["marked_actions"], (label, index, "marked actions")
    )
    for action, recent in py.marcas.items():
        expected = [int(h in recent) for h in range(C.N_EXC)]
        begin = action * C.N_EXC
        actual = buffers["marked_h"][begin:begin + C.N_EXC]
        assert_equal(expected, actual,
                     (label, index, "marked hidden", action))


def exercise(driver, seed, outputs, ticks):
    net = OriginalSNN.Rede(outputs, seed)
    floors = [C.PISO_SOCIAL if action % 3 == 0 else 0
              for action in range(outputs)]
    learn = OriginalLearn.Aprendizado(net, floors)
    cnet, net_buffers, net_owners = make_native(net)
    cl, learning_buffers, learning_owners = bind_learning(net, learn, cnet)
    learning_buffers["net_weights_ih"] = net_buffers["weights_ih"]
    learning_buffers["net_weights_ho"] = net_buffers["weights_ho"]
    learning_buffers["net_threshold_h"] = net_buffers["threshold_h"]
    learning_buffers["net_count_h"] = net_buffers["count_h"]
    assert driver.medve_snn_learning_valid(ct.byref(cl))
    rng = random.Random(seed ^ 0xD5A1)
    count_spikes = 0
    count_rewards = 0
    count_marks = 0
    count_eligibility = 0

    # A bounded, intentional direct current elicits real output spikes:
    # in the production Cerebro this comes from the drives layer.
    for action in range(outputs):
        net.direto[action] = 550 if action % 4 == 0 else 120 + action * 30
        net_buffers["direct"][action] = net.direto[action]

    for tick in range(1, ticks + 1):
        inputs = rng.sample(range(C.N_IN), [0, 9, 24, 55, 85][tick % 5])
        mask = bytearray([1 if (tick + a) % 17 else 0
                          for a in range(outputs)])
        jitter = rng.randrange(16)
        raw_inputs = array("H", inputs)
        with patch.object(OriginalSNN.random, "getrandbits",
                          return_value=jitter) as mocked:
            net.passo(FixedEncoder(inputs), mask)
            mocked.assert_called_once_with(4)
        assert driver.medve_snn_runtime_step(
            ct.byref(cnet), pointer(raw_inputs) if raw_inputs else None,
            len(raw_inputs), pointer(mask), jitter
        ), (seed, tick, "runtime")
        assert cnet.hidden_count == len(net.spk_h)
        assert cnet.output_count == len(net.spk_o)
        count_spikes += len(net.spk_h) + len(net.spk_o)

        learn.passo()
        assert driver.medve_snn_learning_step(
            ct.byref(cl), pointer(raw_inputs) if raw_inputs else None,
            len(raw_inputs)
        ), (seed, tick, "learning")
        assert cl.last_decay_tick == learn.t_decai
        compare(learn, net, cnet, learning_buffers, tick, "passo")

        if tick % 13 == 0:
            action = rng.randrange(outputs)
            reward = rng.choice([-30, -15, -3, 5, 12, 27])
            eta = rng.choice([C.ETA_FILHOTE, C.ETA_ADULTA])
            learn.recompensa(reward, action, eta)
            assert driver.medve_snn_learning_reward(
                ct.byref(cl), action, reward, eta)
            count_rewards += 1
            compare(learn, net, cnet, learning_buffers, tick, "reward")
        if tick % 17 == 0:
            action = (tick // 17) % outputs
            learn.marcar(action)
            assert driver.medve_snn_learning_mark(ct.byref(cl), action)
            count_marks += 1
            compare(learn, net, cnet, learning_buffers, tick, "mark")
        if tick % 29 == 0:
            action = (tick // 17) % outputs
            reward = -8 if tick % 2 == 0 else 18
            eta = C.ETA_ADULTA
            learn.recompensa_atrasada(reward, action, eta)
            assert driver.medve_snn_learning_delayed_reward(
                ct.byref(cl), action, reward, eta)
            compare(learn, net, cnet, learning_buffers, tick, "delayed")
        if tick % C.NORM_TICKS == 0:
            learn.homeostase()
            assert driver.medve_snn_learning_homeostasis(ct.byref(cl))
            compare(learn, net, cnet, learning_buffers, tick, "homeostasis")
        if tick % 180 == 0:
            learn.esquecer()
            assert driver.medve_snn_learning_forget(ct.byref(cl))
            compare(learn, net, cnet, learning_buffers, tick, "forget")
        if any(learn.e):
            count_eligibility += 1

    # Bad indices must be refused without changing weights or tick.
    before = list(net_buffers["weights_ih"])
    invalid = array("H", [C.N_IN])
    assert not driver.medve_snn_learning_step(
        ct.byref(cl), pointer(invalid), 1
    )
    assert before == list(net_buffers["weights_ih"])
    assert not driver.medve_snn_learning_reward(
        ct.byref(cl), outputs, 99, 2
    )
    assert not driver.medve_snn_learning_mark(ct.byref(cl), outputs)
    assert not driver.medve_snn_learning_delayed_reward(
        ct.byref(cl), outputs, 99, 2
    )

    assert count_spikes > 0, (seed, "no neural spikes")
    assert count_rewards > 0 and count_marks > 0
    assert count_eligibility > 0, (seed, "eligibility never exercised")
    assert learning_owners and net_owners  # retain ctypes storage lifetime
    return (count_spikes, count_rewards, count_marks)


def main():
    with tempfile.TemporaryDirectory(prefix="medve-learning-") as tmp:
        driver = library(Path(tmp))
        totals = [0, 0, 0]
        for seed in (117, 2048):
            result = exercise(driver, seed=seed, outputs=11, ticks=220)
            totals = [a + b for a, b in zip(totals, result)]
    print(
        f"OK: original Aprendizado learning == C over 440 coupled ticks, "
        f"{totals[0]} neural spikes, {totals[1]} rewards, "
        f"{totals[2]} marked actions; STDP/R-STDP/decay/homeostasis/"
        "forget/late reward parity"
    )


if __name__ == "__main__":
    main()
