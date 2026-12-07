#!/usr/bin/env python3
"""Compare ORIGINAL companion.relogio and companion.reward to actual C11.

All source semantics are checked, including negative floor division,
interpolated time rewards, real action categories/sound flags, positive
and negative events, habituation and both expiring pending responses.
No fake Python model or board I/O.
"""
import ctypes as ct
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from companion import actions as A, config as Config, relogio as Clock, reward as Reward
from companion.drives import Drives

I16=ct.c_int16
U8=ct.c_uint8
U16=ct.c_uint16
I32=ct.c_int32
I64=ct.c_int64
SIZE=ct.c_size_t
N=A.N_ACOES
assert N==100


class NativeClock(ct.Structure):
    _fields_=[("outputs",SIZE),("weights",ct.POINTER(I16))]


class RewardItem(ct.Structure):
    _fields_=[("value",I32),("action",U16),("reason",ct.c_char_p)]


class RewardResult(ct.Structure):
    _fields_=[("count",SIZE),("items",RewardItem*2)]


class WaitSound(ct.Structure):
    _fields_=[("active",ct.c_bool),("action",U16),("deadline_ms",I64)]


class WaitTouch(ct.Structure):
    _fields_=[("active",ct.c_bool),("action",U16),
              ("deadline_ms",I64),("started_ms",I64),
              ("habituation_at_start",U16)]


class NativeReward(ct.Structure):
    _fields_=[
        ("recent",U16*N),("current_action",U16),("started_ms",I64),
        ("current_habituation",U16),("waiting_sound",WaitSound),
        ("waiting_touch",WaitTouch),("last_reward",I32),
        ("last_reason",ct.c_char_p)
    ]


EVENTS=(
    "estrela","carinho","jogo_fim","jogo_repetiu","social_ok",
    "shh","sacudida_leve","sacudida_forte","desligou","comida",
    "toque","barulho","novidade","other"
)


def library(directory):
    scripts=ROOT/"native/tools"
    subprocess.run([sys.executable,str(scripts/"gen_snn_actions_catalog.py")],
                   check=True)
    subprocess.run([sys.executable,str(scripts/"gen_snn_actions_catalog.py"),
                    "--check"],check=True)
    src=ROOT/"native/components/snn_core"
    binary=directory/"clock_reward.so"
    subprocess.run([
        "cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
        "-fPIC","-shared","-I",str(src),
        str(src/"snn_actions.c"),str(src/"snn_clock.c"),
        str(src/"snn_reward.c"),"-o",str(binary)
    ],check=True)
    c=ct.CDLL(str(binary))
    c.medve_snn_clock_init.argtypes=[ct.POINTER(NativeClock),SIZE,ct.POINTER(I16)]
    c.medve_snn_clock_init.restype=ct.c_bool
    c.medve_snn_clock_cells.argtypes=[
        I64,ct.POINTER(SIZE),ct.POINTER(SIZE),ct.POINTER(I32)]
    c.medve_snn_clock_cells.restype=ct.c_bool
    c.medve_snn_clock_current.argtypes=[
        ct.POINTER(NativeClock),I64,ct.POINTER(I16)]
    c.medve_snn_clock_current.restype=ct.c_bool
    c.medve_snn_clock_reward.argtypes=[
        ct.POINTER(NativeClock),I32,SIZE,I64,I32]
    c.medve_snn_clock_reward.restype=ct.c_bool
    c.medve_snn_clock_forget.argtypes=[ct.POINTER(NativeClock)]
    c.medve_snn_clock_forget.restype=ct.c_bool
    c.medve_snn_reward_init.argtypes=[ct.POINTER(NativeReward)]
    c.medve_snn_reward_habituation.argtypes=[ct.POINTER(NativeReward)]
    c.medve_snn_reward_habituation.restype=ct.c_bool
    c.medve_snn_reward_started.argtypes=[
        ct.POINTER(NativeReward),SIZE,I64,ct.c_bool,ct.POINTER(I32)]
    c.medve_snn_reward_started.restype=ct.c_bool
    c.medve_snn_reward_event.argtypes=[
        ct.POINTER(NativeReward),ct.c_int,I64,ct.POINTER(I32),
        ct.POINTER(RewardResult)]
    c.medve_snn_reward_event.restype=ct.c_bool
    c.medve_snn_reward_tick.argtypes=[
        ct.POINTER(NativeReward),I64,ct.POINTER(RewardResult)]
    c.medve_snn_reward_tick.restype=ct.c_bool
    c.medve_snn_reward_event_name.argtypes=[ct.c_int]
    c.medve_snn_reward_event_name.restype=ct.c_char_p
    return c


def validate_constants():
    csource=(ROOT/"native/components/snn_core/snn_reward.c").read_text(
        encoding="utf-8")
    keys=(
        "R_ESTRELA","R_CARINHO","R_COMIDA","R_RESPONDEU",
        "R_JOGO","R_JOGO_REPETIU","R_SOCIAL","R_TOQUE_QUIETA",
        "R_IGNORADO","R_SOM_SEM_RESPOSTA","R_SOM_SILENCIO",
        "R_SHH","R_SACUDIDA_LEVE","R_SACUDIDA_FORTE",
        "R_DESLIGOU","R_CUSTO_SOM","JANELA_CARINHO",
        "JANELA_RESPOSTA","JANELA_IGNORADO","JANELA_SOM",
        "JANELA_DESLIGOU","HABITUA_MIN")
    for key in keys:
        match=re.search(r"\b"+key+r"\s*=\s*(-?\d+)\b",csource)
        assert match,(key,"missing")
        assert int(match.group(1))==getattr(Config,key),(key,match.group(1))
    clock=(ROOT/"native/components/snn_core/snn_clock.c").read_text(
        encoding="utf-8")
    for key,source in (
        ("K_POS","RELOGIO_K_POS"),("K_NEG","RELOGIO_K"),
        ("FORGET_PCT","ESQUECE_PCT")):
        match=re.search(r"\b"+key+r"\s*=\s*(\d+)",clock)
        assert match and int(match.group(1))==getattr(Config,source)
    assert Config.RELOGIO_BINS==72 and Config.RELOGIO_MAX==1500
    assert tuple(A.CHAMADOS)==tuple(A.INDICE[x] for x in
       ("chamar_baixo","chamar_alto","chamar_atencao_silenciosa"))
    assert A.FISIO==1 and A.QUIETA==0


def check_clock(c):
    rng=random.Random(0x71C0C)
    original=Clock.Relogio(N)
    weights=(I16*(Config.RELOGIO_BINS*N))()
    native=NativeClock()
    assert c.medve_snn_clock_init(ct.byref(native),N,weights)
    assert Clock.NB==72 and Clock.PASSO==20
    # Start with assorted negative and positive learned weights.
    for i in range(len(original.w)):
        value=rng.randint(-1400,1400)
        original.w[i]=value
        weights[i]=value
    for j in range(1100):
        minute=rng.choice([
            0,1,19,20,21,1438,1439,1440,2880,-1,-1440,
            rng.randint(-4800,4800)
        ])
        b,b1,f=Clock.celulas(minute)
        cb,cb1,cf=SIZE(),SIZE(),I32()
        assert c.medve_snn_clock_cells(minute,ct.byref(cb),
                                        ct.byref(cb1),ct.byref(cf))
        assert (b,b1,f)==(cb.value,cb1.value,cf.value),(j,minute)
        old=[rng.randint(-300,300) for _ in range(N)]
        py=__import__("array").array("h",old)
        native_current=(I16*N)(*old)
        original.corrente(minute,py)
        assert c.medve_snn_clock_current(
            ct.byref(native),minute,native_current)
        assert list(native_current)==list(py),("current",j,minute)

        action=rng.randrange(N)
        R=rng.choice((-50,-20,-5,-1,0,1,4,8,15,20,50))
        eta=rng.choice((0,Config.ETA_FILHOTE,Config.ETA_ADULTA))
        original.recompensa(R,action,minute,eta)
        assert c.medve_snn_clock_reward(
            ct.byref(native),R,action,minute,eta)
        assert list(weights)==list(original.w),("reward",j,minute,R)
        if j%97==0:
            original.esquecer()
            assert c.medve_snn_clock_forget(ct.byref(native))
            assert list(weights)==list(original.w),("forget",j)
    before=list(weights)
    assert not c.medve_snn_clock_reward(ct.byref(native),100,N,0,4)
    assert not c.medve_snn_clock_reward(ct.byref(native),100,1,0,-1)
    assert list(weights)==before
    # Invalid overflowing direct current cannot partially mutate outputs.
    for i in range(N):weights[i]=1500
    arr=(I16*N)(*([32760]*N))
    old=list(arr)
    assert not c.medve_snn_clock_current(ct.byref(native),0,arr)
    assert list(arr)==old
    return 1100


def events_result(got):
    return [(got.items[i].value,got.items[i].action,
             got.items[i].reason.decode("ascii"))
            for i in range(got.count)]


def compare_reward(py,native,where):
    assert list(py.n)==list(native.recent),(where,"habituation")
    assert py.acao==native.current_action,(where,"current action")
    assert py.t_acao==native.started_ms,(where,"start time")
    assert py.n_acao==native.current_habituation,(where,"habituated")
    got_s=(
        (native.waiting_sound.action,native.waiting_sound.deadline_ms)
        if native.waiting_sound.active else None)
    got_t=(
        (native.waiting_touch.action,native.waiting_touch.deadline_ms,
         native.waiting_touch.started_ms,
         native.waiting_touch.habituation_at_start)
        if native.waiting_touch.active else None)
    assert got_s==py.esperando_som,(where,"pending sound",got_s,py.esperando_som)
    assert got_t==py.esperando_toque,(where,"pending touch",got_t,py.esperando_toque)
    assert (native.last_reward,
            native.last_reason.decode("ascii"))==py.ultimo,(where,"last")


def check_reward(c):
    py=Reward.Recompensa()
    native=NativeReward()
    c.medve_snn_reward_init(ct.byref(native))
    rng=random.Random(0x71AADA)
    compared=0
    for i,event in enumerate(EVENTS):
        assert c.medve_snn_reward_event_name(i).decode("ascii")==event
    assert not c.medve_snn_reward_event_name(len(EVENTS))
    compare_reward(py,native,"init")
    focus=[
        "ficar_quieta","pedir_comida","pedir_carinho","pedir_brincar",
        "chamar_baixo","chamar_alto","chamar_atencao_silenciosa",
        "cantar_musica","assobiar","dormir","acordar","pedir_abraco",
        "pedir_para_carregar"
    ]
    drives=Drives()
    for iteration in range(650):
        start=300000+iteration*81000
        action=A.INDICE[focus[iteration%len(focus)]] if iteration%3 \
               else rng.randrange(N)
        quiet=bool(iteration%2)
        want=py.acao_iniciada(action,start,quiet)
        cost=I32(-999)
        assert c.medve_snn_reward_started(
            ct.byref(native),action,start,quiet,ct.byref(cost))
        assert want==cost.value,("start intrinsic",iteration)
        compare_reward(py,native,("started",iteration))

        # Rewards credit the current action or the previous unanswered
        # request, using the original Drives.get (x10 -> percent).
        drives.d[Config.D_FOME]=rng.randint(0,1000)
        drives.d[Config.D_AFETO]=rng.randint(0,1000)
        drives.d[Config.D_TEDIO]=rng.randint(0,1000)
        percent=(I32*7)(*(drives.get(k) for k in range(7)))
        event_name=EVENTS[(iteration*7+rng.randrange(14))%len(EVENTS)]
        delay=rng.choice((0,100,3100,5000,10000,30000,62000))
        actual_event=event_name if event_name!="other" else "evento_aleatorio"
        expected=py.evento(actual_event,start+delay,drives)
        result=RewardResult()
        assert c.medve_snn_reward_event(
            ct.byref(native),EVENTS.index(event_name),
            start+delay,percent,ct.byref(result))
        observed=events_result(result)
        assert [(a,b) for a,b,_ in observed]==expected,(
            "event",iteration,actual_event,expected,observed)
        for _,_,reason in observed:
            assert reason==("other" if event_name=="other" else actual_event)
        compare_reward(py,native,("event",iteration))
        compared+=1

        # Two deadlines may expire together, each has its own credit.
        now=start+rng.choice((150,30500,60500,65000))
        expected=py.passo(now)
        expiration=RewardResult()
        assert c.medve_snn_reward_tick(
            ct.byref(native),now,ct.byref(expiration))
        assert events_result(expiration)==expected,(
            "expired",iteration,expected,events_result(expiration))
        compare_reward(py,native,("tick",iteration))
        compared+=1

        if iteration%11==0:
            py.habituacao()
            assert c.medve_snn_reward_habituation(ct.byref(native))
            compare_reward(py,native,("habituation",iteration))
    # Fail closed: invalid event and action do not touch live state.
    unchanged=bytes(native)
    result=RewardResult()
    vals=(I32*7)(*([50]*7))
    assert not c.medve_snn_reward_event(
        ct.byref(native),len(EVENTS),999000,vals,ct.byref(result))
    assert not c.medve_snn_reward_started(
        ct.byref(native),N,999000,False,ct.byref(I32()))
    assert bytes(native)==unchanged
    return compared


def main():
    validate_constants()
    with tempfile.TemporaryDirectory(prefix="medve-clock-reward-") as tmp:
        c=library(Path(tmp))
        clock_ops=check_clock(c)
        reward_ops=check_reward(c)
    print(
        f"OK: original 72-cell time habits {clock_ops} cycles; "
        f"{reward_ops} original reward/event/expiry comparisons, "
        "negative division, delayed penalties, habituation and fallback"
    )


if __name__=="__main__":
    main()
