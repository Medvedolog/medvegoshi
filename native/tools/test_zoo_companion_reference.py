#!/usr/bin/env python3
"""Replay identical taps, food, inactivity and night on original Python
Cerebro and the actual Native Zoo adapter. Only sensor/executor availability
is constrained in the test-side Python reference, not its decision logic."""
import ctypes as C
from pathlib import Path
import tempfile
from unittest.mock import patch

from test_snn_cerebro_parity import (
    Cerebro, NativeCerebro, Playback, RandomCallbacks, compare, copy_initial,
    global_random, library,
)

class Session(C.Structure):
    _fields_=[
        ("brain",C.POINTER(NativeCerebro)),
        *[(n,C.c_int64) for n in ("last_second","last_touch","food_until","last_event")],
        ("touches",C.c_int64*32),("touch_count",C.c_uint),("touch_next",C.c_uint),
        ("touch_region",C.c_int32),("touch_type",C.c_int32),("allowed",C.c_uint8*100),
    ]

class Cue(C.Structure):
    _fields_=[("action",C.c_uint16),("motion",C.c_int),("speech",C.c_char_p),("started",C.c_bool)]

from companion import actions, config

EVENTS={
    8:("carinho",1,0,0), 16:("comida",9,None,None), 34:("estrela",0,0,1),
    58:("toque",10,1,0), 66:("carinho",1,0,0), 79:("shh",5,1,1), 93:("colo",None,0,2), 102:("comida",9,None,None),
}

def run_test(driver, clock_known):
    driver.medve_companion_init.argtypes=[C.POINTER(Session),C.POINTER(NativeCerebro),C.c_int64]
    driver.medve_companion_init.restype=C.c_bool
    driver.medve_companion_carry.argtypes=[C.POINTER(Session),C.c_int64]
    driver.medve_companion_carry.restype=C.c_bool
    driver.medve_companion_event.argtypes=[C.POINTER(Session),C.c_int,C.c_int64]
    driver.medve_companion_event.restype=C.c_bool
    driver.medve_companion_step.argtypes=[C.POINTER(Session),C.c_int64,C.c_int32,
        C.c_bool,C.c_bool,C.POINTER(RandomCallbacks),C.POINTER(Cue)]
    driver.medve_companion_step.restype=C.c_bool

    py=Cerebro(53129)
    ctl,_net,_learn,enc,_clock,weights,net_buf,learn_buf,*keep=copy_initial(driver,py,None,None,None,None)
    s=Session()
    assert driver.medve_companion_init(C.byref(s),C.byref(ctl),0)
    # The source constraints are fed in the reference through availability
    # adapters only: mask unimplemented effects and unobserved board sensors.
    assert sum(s.allowed)==31
    original_available=py.acoes.disponiveis
    original_encode=py.cod.codificar
    original_execute=py._executar
    now_night=False
    def available(ctx,second,mask):
        original_available(dict(ctx,imu=0,mic=0),second,mask)
        for i in range(len(mask)):
            if not s.allowed[i]:
                mask[i]=0
    def encode(senses):
        original_encode(senses)
        for i in (*(range(10) if not clock_known else ()),*range(28,61),*range(100,107)):
            py.cod.ativ[i]=py.cod.rajada[i]=0
    def execute(action,senses,now):
        answer=original_execute(action,senses,now)
        if not clock_known:
            py.min_acao[action]=65535
        return answer
    py.acoes.disponiveis=available
    py.cod.codificar=encode
    if not clock_known:
        py.relogio.corrente=lambda *_:None
        py.relogio.recompensa=lambda *_:None
        py.silencio=lambda _:now_night
    py._executar=execute
    rng=Playback()

    touches=[]
    food_until=0
    last_touch=0
    compared_actions=set()
    for i in range(1,151):
        now=i*1000
        now_night=61<=i<=100
        minute=(1330 if now_night else 540)+i%20 if clock_known else 0
        weekend=clock_known and i>111
        if i==60:
            # Explicit hunger/low-energy starting condition, not a forced action.
            for j,value in ((config.D_FOME,900),(config.D_ENERGIA,150)):
                py.drives.d[j]=ctl.drives.values[j]=value
        if i==65:
            py.drives.d[config.D_ENERGIA]=ctl.drives.values[config.D_ENERGIA]=700
        region=kind=None
        if i in EVENTS:
            event,e,region,kind=EVENTS[i]
            event_at=now-80
            if event!="colo":
                last_touch=event_at
                touches.append(last_touch)
                if event=="comida":
                    food_until=last_touch+60000
                py.evento(event,event_at)
                assert driver.medve_companion_event(C.byref(s),e,event_at)
            else:
                assert driver.medve_companion_carry(C.byref(s),event_at)
        observations=dict(minuto=minute, fim_semana=weekend, toques_60s=sum(now-t<60000 for t in touches),
            sem_toque=(now-last_touch)//1000, noite=now_night, bateria=0, carregando=False,
            orient=0,som_nivel=0,outra=0,outra_estado=0,novidade=0,tempo=None,graus=None,
            comida=int(now<food_until), toque_reg=region,toque_tipo=kind)
        rng.reset()
        with patch.object(global_random,"getrandbits",rng.capture_bits), \
             patch.object(global_random,"randint",rng.capture_noise):
            expected=py.segundo(observations,now)
        cue=Cue()
        assert driver.medve_companion_step(C.byref(s),now,minute if clock_known else -1,weekend,now_night,C.byref(rng.native),C.byref(cue))
        rng.finish()
        assert cue.action==expected,(i,actions.CATALOGO[expected][0],cue.action)
        if cue.started:
            compared_actions.add(actions.CATALOGO[expected][0])
        compare(py,ctl,net_buf,learn_buf,enc,weights,i,"live adapter")
    assert {"dormir","acordar"}<=compared_actions
    print(f"Zoo 'Сам' replay (clock={clock_known}): 150 seconds; actions, inputs, needs, rewards and weights match; "
          f"{len(compared_actions)} distinct started actions")

if __name__=="__main__":
    with tempfile.TemporaryDirectory(prefix="medve-zoo-reference-") as work:
        driver=library(Path(work),game=True)
        for clock_known in (False,True):
            run_test(driver,clock_known)
