#!/usr/bin/env python3
"""Cerebro Python vs production native C full one-second coordinator.

Runs the GENUINE original Python Cerebro and ALL production native C
modules with identical pre-initialized weights, sensory observations,
stochastic draws and owner events. C remains off by default on device.
No ESP-IDF, Flash writes or fabricated neural reference implementation.
"""
from array import array
import ctypes as ct
from pathlib import Path
import random as global_random
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
sys.path.insert(0,str(ROOT/"native/tools"))
from companion import actions as A, clima as Weather, config as Config
from companion.cerebro import Cerebro
from test_snn_runtime_parity import (
    NativeNet, make_native, pointer, assert_equal
)
from test_snn_learning_parity import NativeLearning, bind_learning
from test_snn_encoder_parity import (
    NativeEncoder, Senses, translate as translate_senses
)
from test_snn_clock_reward_parity import (
    NativeClock, NativeReward, RewardResult, compare_reward
)
from test_snn_actions_parity import State as NativeActions

I16=ct.c_int16
I32=ct.c_int32
I64=ct.c_int64
U8=ct.c_uint8
U16=ct.c_uint16
U32=ct.c_uint32
SIZE=ct.c_size_t
N=A.N_ACOES
assert N==100


class Drives(ct.Structure):
    _fields_=[
        ("values",I16*7),
        ("sleeping",ct.c_bool),
        ("interacted",ct.c_bool),
        ("affection_ever_60",ct.c_bool),
        ("minutes",U32),
        ("climate",I32*4),
    ]


class Sample(ct.Structure):
    _fields_=[
        ("senses",Senses),
        ("food",I32),("voice",I32),("wifi",I32),
        ("outside",I32),("pattern",I32),("afs",I32),
        ("other_energy",I32),("touched",I32),("dna_new",I32),
    ]


class RandomCallbacks(ct.Structure):
    pass


BITS=ct.CFUNCTYPE(U8,ct.c_void_p,ct.c_uint)
NOISE=ct.CFUNCTYPE(I16,ct.c_void_p,I32)
RandomCallbacks._fields_=[
    ("get_bits",BITS),("get_noise",NOISE),("user",ct.c_void_p)
]


class NativeCerebro(ct.Structure):
    _fields_=[
        ("net",ct.POINTER(NativeNet)),
        ("learn",ct.POINTER(NativeLearning)),
        ("encoder",ct.POINTER(NativeEncoder)),
        ("clock",ct.POINTER(NativeClock)),
        ("drives",Drives),
        ("actions",NativeActions),
        ("rewards",NativeReward),
        ("mask",U8*N),
        ("action_minute",U16*N),
        ("today",U32*N),
        ("yesterday",U32*N),
        ("event_ms",I64*8),
        ("age_seconds",U32),
        ("executed_neural_ticks",U32),
        ("last_second_ms",I64),
        ("minute",I32),
        ("pending_response",I32),
        ("last_action",U16),
        ("action_sleep",U16),("action_wake",U16),
        ("action_lie",U16),
        ("request_food",U16),("request_affection",U16),
        ("hide_face",U16),
        ("noise_amplitude",I16),
        ("strong_stimulus",ct.c_bool),
        ("ready",ct.c_bool),
    ]


def library(tempdir, *, game=False):
    source=ROOT/"native/components/snn_core"
    generator=str(ROOT/"native/tools/gen_snn_actions_catalog.py")
    subprocess.run([sys.executable,generator],check=True)
    subprocess.run([sys.executable,generator,"--check"],check=True)
    out=tempdir/"cerebro.so"
    files=("snn_kernel.c","snn_runtime.c","snn_encoder.c",
           "snn_learning.c","snn_actions.c","snn_clock.c",
           "snn_reward.c","snn_drives.c","snn_cerebro.c")
    if game:
        subprocess.run([sys.executable,str(ROOT/"native/tools/gen_snn_expression.py")],check=True)
        files+=("snn_expression.c","snn_zoo_companion.c")
    subprocess.run([
        "cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
        "-fPIC","-shared","-I",str(source),
        *[str(source/name) for name in files],
        "-o",str(out)
    ],check=True)
    lib=ct.CDLL(str(out))
    lib.medve_snn_encoder_init.argtypes=[ct.POINTER(NativeEncoder)]
    lib.medve_snn_clock_init.argtypes=[
        ct.POINTER(NativeClock),SIZE,ct.POINTER(I16)]
    lib.medve_snn_clock_init.restype=ct.c_bool
    lib.medve_snn_cerebro_init.argtypes=[
        ct.POINTER(NativeCerebro),ct.POINTER(NativeNet),
        ct.POINTER(NativeLearning),ct.POINTER(NativeEncoder),
        ct.POINTER(NativeClock)]
    lib.medve_snn_cerebro_init.restype=ct.c_bool
    lib.medve_snn_cerebro_event.argtypes=[
        ct.POINTER(NativeCerebro),ct.c_int,I64]
    lib.medve_snn_cerebro_event.restype=ct.c_bool
    lib.medve_snn_cerebro_second.argtypes=[
        ct.POINTER(NativeCerebro),ct.POINTER(Sample),I64,
        ct.POINTER(RandomCallbacks),ct.POINTER(U16)]
    lib.medve_snn_cerebro_second.restype=ct.c_bool
    return lib


def make_sample(s):
    # Existing verified Python-to-C encoder parity adapter:
    # at this moment Cerebro still has not added neural drive fields.
    source=dict(s)
    source["drives"]=[0]*7
    source["ultima"]=0
    source["resposta"]=-1
    senses=translate_senses(source)
    return Sample(
        senses=senses,food=s.get("comida",0),voice=s.get("voz",0),
        wifi=s.get("wifi",0),outside=s.get("fora",0),
        pattern=s.get("padrao",0),afs=s.get("afs",0),
        other_energy=s.get("outra_energia",0),
        touched=s.get("tocada",0),dna_new=s.get("dna_novo",0)
    )


def observations(second,seed):
    r=global_random.Random(seed*997+second*47)
    minutes=(second*11+seed*3)%1440
    data={
        "minuto":minutes,"fim_semana":bool(second%7==0),
        "toques_60s":r.randrange(15),
        "sem_toque":r.randrange(750),
        "orient":r.randrange(4),
        "som_nivel":r.randrange(95),
        "noite": bool(minutes<420 or minutes>=1260),
        "bateria":r.randrange(5,101),
        "carregando":bool(r.randrange(2)),
        "outra":r.randrange(4),
        "outra_estado":r.randrange(64),
        "novidade":r.randrange(90),
        "tempo":("sol","nublado","chuva","tempestade",None)[second%5],
        "graus":(-5,12,22,32,None)[second%5],
        "comida":int(second%23==0),
        "voz":int(second%4==0),
        "wifi":int(second%3!=0),
        "fora":int(second%13==0),
        "padrao":int(second%17==0),
        "afs":(second*3)%100,
        "outra_energia":(second*5)%100,
        "tocada":int(second%19==0),
        "dna_novo":int(second%53==0),
    }
    if second%3==0:
        data["toque_reg"]=r.randrange(4)
    if second%4==0:
        data["toque_tipo"]=r.randrange(4)
    if second%5==0:
        data["mov"]=r.randrange(4)
    if second%6==0:
        data["som_evento"]=r.randrange(3)
    return data


class Playback:
    def __init__(self):
        self.trace=[]
        self.index=0
        self.generator=global_random.Random(0xB34C0FFEE)
        self.bits_cb=BITS(self.bits)
        self.noise_cb=NOISE(self.noise)
        self.native=RandomCallbacks(self.bits_cb,self.noise_cb,None)

    def capture_bits(self,bits):
        value=self.generator.getrandbits(bits)
        self.trace.append((bits,value))
        return value

    def capture_noise(self,lo,hi):
        assert lo == -hi and hi in (15,30)
        value=self.generator.randint(lo,hi)
        self.trace.append(("noise",value,hi))
        return value

    def bits(self,unused,bits):
        assert self.index < len(self.trace),("exhausted",self.index)
        event=self.trace[self.index]
        self.index+=1
        assert event[0]==bits,("bits",self.index,event,bits)
        return event[1]

    def noise(self,unused,amplitude):
        assert self.index < len(self.trace),("exhausted",self.index)
        event=self.trace[self.index]
        self.index+=1
        assert event[0]=="noise" and event[2]==amplitude,(
            "noise",self.index,event,amplitude)
        return event[1]

    def reset(self):
        self.trace=[]
        self.index=0

    def finish(self):
        assert self.index==len(self.trace),(
            "leftover randomness",len(self.trace)-self.index)


def copy_initial(c,py,net,learn,encoder,clock):
    cnet,net_buf,net_owners=make_native(py.rede)
    learning,c_buf,c_owners=bind_learning(py.rede,py.apr,cnet)
    encoder_obj=NativeEncoder()
    c.medve_snn_encoder_init(ct.byref(encoder_obj))
    clock_weights=(I16*(72*N))(*py.relogio.w)
    clock_obj=NativeClock()
    assert c.medve_snn_clock_init(
        ct.byref(clock_obj),N,clock_weights)
    ctl=NativeCerebro()
    assert c.medve_snn_cerebro_init(
        ct.byref(ctl),ct.byref(cnet),ct.byref(learning),
        ct.byref(encoder_obj),ct.byref(clock_obj))
    c_buf["wih"]=net_buf["weights_ih"]
    c_buf["who"]=net_buf["weights_ho"]
    return ctl,cnet,learning,encoder_obj,clock_obj,clock_weights,\
        net_buf,c_buf,net_owners,c_owners


def compare(py,ctl,net_buf,learn_buf,encoder_obj,clock_weights,
            case,stage):
    key=(case,stage)
    assert ctl.age_seconds==py.idade_s,(key,"age")
    assert ctl.minute==py.minuto,(key,"minute")
    assert ctl.last_action==py.ultima,(key,"last")
    assert ctl.executed_neural_ticks==py.ticks_rodados,(key,"total")
    assert ctl.net.contents.tick==py.rede.t,(key,"network time")
    assert ctl.actions.current==py.acoes.atual,(key,"current action")
    assert ctl.actions.lock_end==py.acoes.fim,(key,"lock")
    assert list(ctl.actions.last_started)==py.acoes.ultima_vez,(key,"cooldowns")
    assert list(ctl.action_minute)==list(py.min_acao),(key,"credit time")
    assert list(ctl.today)==list(py.vezes),(key,"today")
    assert list(ctl.yesterday)==list(py.vezes_ontem),(key,"yesterday")
    assert ctl.pending_response == (
        -1 if py.resposta is None else py.resposta),(key,"response")
    assert ctl.strong_stimulus==py.forte,(key,"stimulus")
    assert_equal(py.drives.d,ctl.drives.values,(key,"drives"))
    assert ctl.drives.sleeping==py.drives.dormindo,(key,"sleeping")
    assert ctl.drives.interacted==py.drives.interagiu,(key,"interacted")
    assert ctl.drives.affection_ever_60==py.drives.afeto_ja_60,(
        key,"mature")
    assert ctl.drives.minutes==py.drives._min,(key,"minutes")
    assert list(ctl.drives.climate)==list(py.drives.clima),(key,"climate")
    compare_reward(py.rec,ctl.rewards,(key,"reward state"))
    assert_equal(py.relogio.w,clock_weights,(key,"time habits"))
    assert ctl.learn.contents.last_decay_tick==py.apr.t_decai,(
        key,"learning decay timestamp")
    assert_equal(py.apr.e,learn_buf["eligibility"],(key,"eligibility"))
    assert_equal(py.rede.w_ih,net_buf["weights_ih"],(key,"input weights"))
    assert_equal(py.rede.w_ho,net_buf["weights_ho"],(key,"output weights"))
    assert_equal(py.rede.th_h,net_buf["threshold_h"],(key,"threshold"))
    assert_equal(py.rede.v_h,net_buf["voltage_h"],(key,"hidden membrane"))
    assert_equal(py.rede.v_o,net_buf["voltage_o"],(key,"output membrane"))
    assert_equal(py.rede.ult_h,net_buf["last_hidden"],(key,"last hidden"))
    assert_equal(py.rede.ult_o,net_buf["last_output"],(key,"last output"))
    assert_equal(py.rede.contagem,net_buf["count_o"],(key,"output counts"))
    assert_equal(py.rede.direto,net_buf["direct"],(key,"direct current"))
    assert_equal(py.rede._rtab,net_buf["noise"],(key,"noise table"))
    assert ctl.net.contents.noise_index==py.rede._rk,(key,"noise index")
    assert_equal(py.cod.ativ,encoder_obj.activation,(key,"encoded inputs"))
    assert_equal(py.cod.rajada,encoder_obj.burst,(key,"event bursts"))
    assert_equal(py.cod.p_max,encoder_obj.max_probability,(key,"p_max"))


def exercise(driver,seed,total):
    py=Cerebro(seed)
    ctl,cnet,learn,enc,clock,weights,net_buf,learn_buf,net_keep,\
        learn_keep=copy_initial(driver,py,None,None,None,None)
    rng=Playback()
    event_names=("carinho","estrela","comida","toque","jogo_fim",
                 "sacudida_forte","shh","novidade","barulho","desligou")
    all_decisions=0
    for second in range(total):
        now=second*1000
        if second in (3,7,9,15,23,26,34,41,52,61,72,80):
            name=event_names[(second+seed)%len(event_names)]
            py.evento(name,now-25 if now>=25 else now)
            index={
                "estrela":0,"carinho":1,"jogo_fim":2,
                "shh":5,"sacudida_forte":7,"desligou":8,
                "comida":9,"toque":10,"barulho":11,"novidade":12,
            }[name]
            assert driver.medve_snn_cerebro_event(
                ct.byref(ctl),index,now-25 if now>=25 else now)
            compare(py,ctl,net_buf,learn_buf,enc,weights,second,"event")
        senses=observations(second,seed)
        c_sample=make_sample(senses)
        rng.reset()
        with patch.object(global_random,"getrandbits",rng.capture_bits),\
             patch.object(global_random,"randint",rng.capture_noise):
            expected=py.segundo(senses,now)
        selected=U16(65535)
        assert driver.medve_snn_cerebro_second(
            ct.byref(ctl),ct.byref(c_sample),now,
            ct.byref(rng.native),ct.byref(selected)),(
                "c step failed",seed,second)
        rng.finish()
        assert selected.value==expected,(
            "action",seed,second,expected,selected.value)
        compare(py,ctl,net_buf,learn_buf,enc,weights,second,"second")
        all_decisions+=1
    assert net_keep and learn_keep
    assert all_decisions==total
    return ctl.executed_neural_ticks,py.ultima


def main():
    with tempfile.TemporaryDirectory(prefix="medve-cerebro-") as raw:
        driver=library(Path(raw))
        r1=exercise(driver,17,85)
        r2=exercise(driver,81,75)
    print(
        "OK: original full Cerebro.segundo == native C for 160 "
        f"seconds, {r1[0]+r2[0]} neural ticks, drives/clock/"
        "STDP/reward/100-action choices, replayed RNG and owner events"
    )


if __name__=="__main__":
    main()
