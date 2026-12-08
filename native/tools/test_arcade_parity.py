#!/usr/bin/env python3
"""Replay the unmodified MicroPython games against the native rules."""
import ctypes as C
from pathlib import Path
import os
import shlex
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from ports import es3c28p_games as source

WRAPPER=r"""
#include "arcade.h"
static medve_arcade_t s;
static uint32_t rng;
static uint8_t rnd(void *ctx) {
    (void)ctx;
    rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
    return (uint8_t)rng;
}
int start(int g,int64_t t,uint32_t seed) {
    rng=seed;
    return medve_arcade_start(&s,g,t,rnd,0);
}
int frame(int64_t t) { return medve_arcade_frame(&s,t,rnd,0); }
int contact(int64_t t,int pressed,int x,int y) { return medve_arcade_contact(&s,t,pressed,x,y,rnd,0); }
int x(void){return s.x;} int y(void){return s.y;}
uint32_t points(void){return s.points;} uint32_t misses(void){return s.missed;}
void stop(void){medve_arcade_stop(&s);}
"""


class Rand:
    def __init__(self,seed):
        self.x=seed

    def getrandbits(self,bits):
        assert bits==8
        self.x^=(self.x<<13)&0xffffffff
        self.x^=self.x>>17
        self.x^=(self.x<<5)&0xffffffff
        return self.x&255


class PythonGame:
    def __init__(self,mode,n):
        self.mode,self.n=mode,n
        self.i,self.t,self.buttons=0,0,0
        self.frames=[]
        self.touches=[]
        self.last_xy=(0,0)
        self.rect=None
        self.score=None

    def ticks_ms(self):
        return self.t

    def ticks_diff(self,a,b):
        return a-b

    def sleep_ms(self,ms):
        self.i+=1
        self.t+=ms+(240 if self.i%49==0 else 0)

    def fill(self,color):
        self.rect=None

    def fill_rect(self,x,y,w,h,color):
        assert w==h==(20 if self.mode==0 else 26)
        assert color==("acc" if self.mode==0 else "green")
        self.rect=(x+w//2,y+h//2)

    def text(self,fb,label,x,y,color):
        if label.startswith("Очки: "):
            self.score=int(label.split()[-1])

    def mostrar(self):
        self.last_xy=self.rect
        self.frames.append((self.t,*self.rect,self.score))

    def ler(self):
        x,y=self.last_xy
        kind=self.i%13
        # Boundary hits, outside misses, release and held repetitions.
        p=(x+20,y-20) if kind in (3,4,5) else (x+21,y) if kind==8 else None
        self.touches.append((self.t,p))
        return p

    def value(self):
        if self.i+1<self.n:
            return 1
        self.buttons+=1
        return 0 if self.buttons==1 else 1


def main():
    n=1800
    compared=0
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)
        (path/"probe.c").write_text(WRAPPER)
        output=path/"probe.so"
        subprocess.run([*shlex.split(os.environ.get("CC","cc")), "-std=c11",
                        "-O2","-Wall","-Wextra","-Werror","-shared","-fPIC",
                        "-I",str(ROOT/"native/components/zoo_core"),
                        str(path/"probe.c"),"-o",str(output)],check=True)
        native=C.CDLL(str(output))
        native.start.argtypes=[C.c_int,C.c_int64,C.c_uint32]
        native.frame.argtypes=[C.c_int64]
        native.contact.argtypes=[C.c_int64,C.c_int,C.c_int,C.c_int]
        native.points.restype=C.c_uint32
        native.misses.restype=C.c_uint32
        for mode in (0,1):
            seed=0x5E9F1949+mode
            game=PythonGame(mode,n)
            home=SimpleNamespace(_text=game.text,PAPER="paper",INK="ink",
                                 ACCENT="acc",RED="red",GREEN="green")
            profile=SimpleNamespace(tela=SimpleNamespace(fb=game,mostrar=game.mostrar),
                                    toque=game,botao=game)
            with patch.dict(sys.modules,{"ports.es3c28p_home":home}),patch.object(source,"random",Rand(seed)):
                want=source.run(profile,mode,game)
            assert native.start(mode,0,seed)
            expected=iter(game.frames)
            for now,p in game.touches:
                if native.frame(now):
                    assert next(expected)==(now,native.x(),native.y(),native.points())
                    compared+=1
                native.contact(now,bool(p),*(p or (0,0)))
            assert next(expected,None) is None
            assert want==native.points()>0
            assert not native.frame(-1)
            native.stop()
            assert not native.contact(game.t,True,native.x(),native.y())
            assert not native.frame(game.t+100)
        # With no taps, falling stars retain the missed reset; timed
        # paws switch only after 3500 ms on an eligible 80 ms frame.
        assert native.start(0,200,234)
        for t in range(280,6000,80):
            assert native.frame(t)
        assert native.misses()==1 and native.y()>=50
        assert native.start(1,0,234)
        assert native.frame(3500) and native.y()==45
        assert not native.frame(3501)
        assert native.frame(3580) and 65<=native.y()<220
    print(f"Native arcade: both unmodified Python games, {compared} matching frames, holds, misses and timer bounds")


if __name__=="__main__":
    main()
