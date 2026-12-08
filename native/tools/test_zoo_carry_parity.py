#!/usr/bin/env python3
"""Replay source Vida carry geometry against the real C controller."""
import ctypes as C
import math
import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile
from freeze_vida_reference import vida

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "native/components/zoo_core"
WRAPPER = """
#include "zoo_carry.h"
static medve_zoo_carry_t state;
void start(int x,int px,int py) {
    medve_carry_cancel(&state);
    medve_carry_begin(&state,1000,x,104,px,py);
}
void drag(int now,int x,int y) { medve_carry_drag(&state,now,x,y); }
int drop(int now) {
    int x=-1;
    medve_carry_release(&state,now,104,&x);
    return x;
}
int tick(int now,double *out) {
    medve_carry_advance(&state,now);
    medve_carry_pose_t p;
    if(!medve_carry_pose(&state,now,104,&p))return 0;
    out[0]=p.x;out[1]=p.dy;out[2]=p.sx;out[3]=p.sy;
    return state.phase;
}
"""


def main():
    random.seed(342)
    checked=0
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        (folder/"probe.c").write_text(WRAPPER)
        output=folder/"probe.so"
        subprocess.run([*shlex.split(os.environ.get("CC","cc")), "-std=c11",
                        "-O2","-shared","-fPIC","-I",str(CORE),str(folder/"probe.c"),
                        "-lm","-o",str(output)],check=True)
        native=C.CDLL(str(output))
        native.start.argtypes=[C.c_int]*3
        native.drag.argtypes=[C.c_int]*3
        native.drop.argtypes=[C.c_int]
        native.tick.argtypes=[C.c_int,C.POINTER(C.c_double)]
        p=(C.c_double*4)()
        for x in (45,99,120,165,190):
            for dx in (-130,-30,0,85,130):
                for dy in (-65,-25,-4,0,15):
                    L=vida.nova("capi",1000,x)
                    py_y=vida.FEET-14
                    vida.pegar(L,1000,x+1,py_y)
                    native.start(x,x+1,90)
                    vida.arrastar(L,1050,x+1+dx,py_y+dy)
                    native.drag(1050,x+1+dx,90+dy)
                    for now in (1050,1431,1900,1901,2000):
                        out=vida.passo(L,now,False,"dia")
                        lp=out["lp"]
                        assert native.tick(now,p)==1 and out["move"]=="colo"
                        wants=[out["x"]+lp["dx"],lp["dy"],lp["sx"],lp["sy"]]
                        assert all(math.isclose(a,b,abs_tol=1e-10) for a,b in zip(p,wants))
                        checked+=1
                    vida.soltar(L,2100)
                    assert native.drop(2100)==L["x"]
                    for now in range(2100,2900,19):
                        out=vida.passo(L,now,False,"dia")
                        lp=out["lp"] or {}
                        if out["move"] not in ("caindo","aterrissar"):
                            break
                        # C returns no pose on the exact native end frame;
                        # Python can still expose its final idle-sized pose.
                        result=native.tick(now,p)
                        if not result: break
                        assert result==(2 if out["move"]=="caindo" else 3), (out,result)
                        wants=[out["x"],lp.get("dy",0),lp["sx"],lp["sy"]]
                        assert all(math.isclose(a,b,abs_tol=1e-10) for a,b in zip(p,wants)), (now,list(p),wants)
                        checked+=1
        for pace in (100,200,234,300,450):
            L=vida.nova("capi",1000,120)
            vida.pegar(L,1000,121,vida.FEET-14)
            native.start(120,121,90)
            for i in range(4):
                t=1050+pace*i
                x=114 if i%2 else 128
                vida.arrastar(L,t,x,vida.FEET-14)
                native.drag(t,x,90)
                out=vida.passo(L,t,False,"dia")
                assert native.tick(t,p)==1
                assert math.isclose(out["x"]+out["lp"]["dx"],p[0],abs_tol=1e-10)
                checked+=1
    print(f"Zoo carry: {checked} held, fall and landing frames match original Vida")


if __name__=="__main__":
    main()
