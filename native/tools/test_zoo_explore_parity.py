#!/usr/bin/env python3
"""Replay the actual MicroPython explore controller against pure C."""
import ast
import ctypes as C
from pathlib import Path
import math
import random
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]

class Model(C.Structure):
    _fields_=[*( (k,C.c_int64) for k in ("last","last_step","last_tap","jump_at") ),
              ("offset",C.c_int32),("coins",C.c_int32),("world",C.c_int32*32),
              ("count",C.c_uint8),("taps",C.c_uint8*2),
              ("automatic",C.c_int8),("last_side",C.c_int8),("direction",C.c_int8)]

class Input(C.Structure):
    _fields_=[("awake",C.c_bool),("held",C.c_bool),("blocked",C.c_bool),
              ("x",C.c_int32),("pressed_at",C.c_int64)]

class Time:
    ticks_diff=staticmethod(lambda x,y:x-y)
    ticks_add=staticmethod(lambda x,y:x+y)

class Sound:
    def __init__(self):
        self.events=0
    def tocar(self,name):
        self.events|={"pulo":1,"clique":2,"moeda":4}[name]

GAP=C.CFUNCTYPE(C.c_uint,C.c_void_p)

def run(lib):
    P=C.POINTER(Model)
    lib.medve_explore_init.argtypes=(P,C.c_int64)
    lib.medve_explore_init.restype=None
    lib.medve_explore_tap.argtypes=(P,C.c_int64,C.c_int32)
    lib.medve_explore_tap.restype=C.c_bool
    lib.medve_explore_step.argtypes=(P,C.c_int64,C.POINTER(Input),GAP,C.c_void_p,C.POINTER(C.c_uint))
    lib.medve_explore_step.restype=C.c_bool
    lib.medve_explore_feet_delta.argtypes=(P,C.c_int64,C.c_bool)
    lib.medve_explore_feet_delta.restype=C.c_int

    parsed=ast.parse((ROOT/"main.py").read_text())
    source=ast.Module(body=[n for n in parsed.body if isinstance(n,ast.FunctionDef)
                           and n.name in ("resolver_toques","atualizar_passeio")],type_ignores=[])
    salt=random.Random(137)
    ref=random.Random(27182)
    native=random.Random(27182)
    @GAP
    def gap(_):
        return native.randint(50,110)
    sound=Sound()
    env=dict(ex_off=0,ex_moedas=0,ex_pulo=-10000,ex_passo=0,ex_auto=0,ex_toques=[],
             ex_mundo=[180+n*70+(n%3)*22 for n in range(12)],
             TOQUE_JANELA=350,time=Time,som=sound,W=240,random=ref)
    env["dormindo"]=lambda:not env["awake"]
    env["fase_vida"]=lambda:"adulto"
    exec(compile(source,"main.py","exec"),env)
    c=Model()
    lib.medve_explore_init(C.byref(c),0)
    now=0
    events_seen=0
    for i in range(3500):
        now+=salt.choice([20,40,60,80,100,150,500,700])
        angle=i%61
        awake=i%43<38
        side=(i//53)%2
        # Same-side triples are explicit, not dependent on random tap spacing.
        if angle in (0,10,20):
            for back in (60,30,0) if angle==10 else (0,):
                x=220 if angle in (0,10) or side else 1
                t=max(c.last,now-back)
                env["ex_toques"].append((t,1 if x>=120 else -1))
                assert lib.medve_explore_tap(C.byref(c),t,x)
        x=228 if (i%115)<94 else 10
        held=i%15<12
        blocked=i%19==0
        pressed=max(0,now-(80 if i%7==0 else 300))
        env.update(awake=awake,tocando=held,menu_borda=int(blocked),
                   toque_ini=(x,0,pressed),toque_ult=(x,0,now))
        sound.events=0
        env["atualizar_passeio"](now)
        out=C.c_uint()
        frame=Input(awake,held,blocked,x,pressed)
        assert lib.medve_explore_step(C.byref(c),now,C.byref(frame),gap,None,C.byref(out)),i
        events_seen|=out.value
        assert out.value==sound.events,(i,"events",out.value,sound.events)
        assert (c.offset,c.coins,c.automatic)==(env["ex_off"],env["ex_moedas"],env["ex_auto"]),i
        assert list(c.world[:c.count])==env["ex_mundo"],i
        if not awake:
            delta=int(math.sin(now/900))
        elif c.jump_at>=0 and 0<=now-c.jump_at<600:
            delta=-int(math.sin(math.pi*((now-c.jump_at)/600))*40)
        elif c.direction:
            delta=-int(abs(math.sin(now/90))*6)
        else:
            delta=0
        assert lib.medve_explore_feet_delta(C.byref(c),now,awake)==delta
    assert c.coins>30 and events_seen==7
    print(f"Zoo Explore: 3500 source ticks, {c.coins} coins, walking, jump, triple tap and sleep agree")

if __name__=="__main__":
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/"roam.so"
        directory=ROOT/"native/components/zoo_core"
        subprocess.run(["cc","-std=c11","-O2","-fPIC","-shared","-Wall","-Wextra","-Werror",
                        str(directory/"zoo_explore.c"),"-lm","-o",str(lib)],check=True)
        run(C.CDLL(str(lib)))
