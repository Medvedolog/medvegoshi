#!/usr/bin/env python3
"""Compare geometry of the rendered autonomous moves with source Vida."""
from pathlib import Path
import ctypes as C
import ast
import math
import sys
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
import vida

class Pose(C.Structure):
    _fields_=[(s,C.c_double) for s in ("dx","dy","sx","sy","hide")]+[(s,C.c_bool) for s in ("flip","hole","dirt")]

with tempfile.TemporaryDirectory() as d:
    native=Path(d)/"motions.so"
    subprocess.run(["cc","-Wall","-Wextra","-Werror","-std=c11","-shared","-fPIC",
        str(ROOT/"native/components/zoo_core/vida_companion_motion.c"),"-lm","-o",str(native)],check=True)
    lib=C.CDLL(str(native))
    lib.medve_vida_cue_pose.argtypes=[C.c_int,C.c_int64,C.POINTER(Pose)]
    lib.medve_vida_cue_pose.restype=C.c_bool
    lib.medve_vida_cue_duration.argtypes=[C.c_int]
    lib.medve_vida_cue_duration.restype=C.c_uint
    total=0
    for i,name in enumerate(("pular","dancar","girar","comemorar","tremer","rir","olhar","susto","chegarPerto","esconder")):
        duration, original=vida.MOVES[name]
        assert lib.medve_vida_cue_duration(i)==duration
        p=Pose()
        for ms in range(duration+1):
            o=original(ms/duration,ms)
            assert lib.medve_vida_cue_pose(i,ms,C.byref(p))
            for field,neutral in (("dx",0),("dy",0),("sx",1),("sy",1),("hide",0)):
                assert abs(getattr(p,field)-o.get(field,neutral))<1e-10,(name,ms,field)
            assert p.flip==(o.get("flip",1)<0),(name,ms,"flip")
            assert p.hole==("buraco" in o.get("fx",()))
            assert p.dirt==("terra" in o.get("fx",()))
            total+=1
        assert not lib.medve_vida_cue_pose(i,duration+1,C.byref(p))
    print(f"Zoo 'Сам' movement geometry: {total} source-matched time points, 10 motions")

    # Execute the real MicroPython confetti branch with a framebuffer sink.
    # Palette and drawing code come from source, not a second hand-written formula.
    source=ast.parse((ROOT/"desenho.py").read_text())
    scope={"math":math}
    targets={"VERMELHO","AMARELO","STAT","BRANCO","CREME","INK"}
    items=[n for n in source.body if
           (isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id in targets
                                            for t in n.targets)) or
           (isinstance(n,ast.FunctionDef) and n.name in ("ri","_fx_depois","_estrela4","_nota"))]
    exec(compile(ast.Module(body=items,type_ignores=[]),"desenho.py","exec"),scope)
    fx=lib.medve_vida_party_confetti
    fx.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_int,C.c_int64]
    fx.restype=C.c_bool
    duration,party=vida.MOVES["comemorar"]
    w,h=80,67
    checked=0
    for cx,top,step in ((40,25,1),(1,3,7),(79,64,7),(-10,22,17),(80,-7,17)):
        for ms in range(0,duration+1,step):
            want=[0]*(w*h)
            def rect(x,y,rw,rh,c):
                x,y,rw,rh=(scope["ri"](v) for v in (x,y,rw,rh))
                rgb=(c[0]>>3)<<11 | (c[1]>>2)<<5 | c[2]>>3
                for yy in range(max(y,0),min(y+rh,h)):
                    for xx in range(max(x,0),min(x+rw,w)):
                        want[yy*w+xx]=rgb
            scope["rect"]=rect
            active="confete" in party(ms/duration,ms).get("fx",())
            if active:
                scope["_fx_depois"]("confete",dict(cx=cx,top=top,head=0,half=0),ms,ms,0)
            buf=(C.c_uint16*(w*h+2))()
            buf[0]=0x1234; buf[-1]=0x5678
            ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
            assert fx(ptr,w,h,cx,top,ms)==active,(cx,top,ms)
            assert buf[0]==0x1234 and buf[-1]==0x5678
            assert buf[1:-1]==want,(cx,top,ms)
            checked+=1
    print(f"Party confetti: {checked} original framebuffer frames and clipping cases")

    sparkle=lib.medve_vida_spin_sparkles
    sparkle.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_int,
                      C.c_double,C.c_int64,C.c_int64]
    sparkle.restype=C.c_bool
    duration,spin=vida.MOVES["girar"]
    cases=0
    for cx,top,half,step in ((40,14,14.25,1),(3,3,7.5,7),(79,64,7.5,7),(36,-8,2.1,13)):
        # Include the onset, final frame, and the first out-of-range frame.
        for ms in sorted(set(range(0,duration+2,step)) | {1260,1261,duration,duration+1}):
            for clock in (ms,ms+120):
                want=[0]*(w*h)
                active=ms<=duration and "brilho" in spin(ms/duration,ms).get("fx",())
                if active:
                    scope["_fx_depois"]("brilho",
                        dict(cx=cx,top=top,head=0,half=half),clock,ms,0)
                buf=(C.c_uint16*(w*h+2))()
                buf[0]=0x1234; buf[-1]=0x5678
                ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
                assert sparkle(ptr,w,h,cx,top,half,clock,ms)==active,(cx,top,half,clock,ms)
                assert buf[0]==0x1234 and buf[-1]==0x5678
                assert buf[1:-1]==want,(cx,top,half,clock,ms)
                cases+=1
    print(f"Spin sparkles: {cases} original frames, phase and clipping cases")

    notes=lib.medve_vida_dance_notes
    notes.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_int,
                    C.c_double,C.c_int64]
    notes.restype=C.c_bool
    duration,dance=vida.MOVES["dancar"]
    checked=0
    def ell(x,y,rx,ry,c):
        assert (rx,ry)==(3,2.5)
        x,y=scope["ri"](x),scope["ri"](y)
        # Filled 3x3 radius mask of MicroPython v1.28 framebuf_ellipse.
        # Fixture is expressed as pixel rows, independently of the C blit.
        rows=("..###..",".#####.","#######","#######","#######",".#####.","..###..")
        for j,row in enumerate(rows):
            for k,ch in enumerate(row):
                if ch=="#":
                    rect(x+k-3,y+j-3,1,1,c)
    scope["ell"]=ell
    for cx,top,half,step in ((43,19,17.4,1),(3,3,7.5,17),(79,64,7.5,17),(36,-8,2.1,19)):
        for ms in sorted(set(range(0,duration+2,step)) | {duration-1,duration,duration+1}):
            want=[0]*(w*h)
            active=ms<=duration and "notas" in dance(ms/duration,ms).get("fx",())
            if active:
                scope["_fx_depois"]("notas",dict(cx=cx,top=top,head=0,half=half),ms,ms,0)
            buf=(C.c_uint16*(w*h+2))()
            buf[0]=0x1234; buf[-1]=0x5678
            ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
            assert notes(ptr,w,h,cx,top,half,ms)==active,(cx,top,half,ms)
            assert buf[0]==0x1234 and buf[-1]==0x5678
            assert buf[1:-1]==want,(cx,top,half,ms)
            checked+=1
    print(f"Dance notes: {checked} original frames, pixel shapes and clipping cases")

    frost=lib.medve_vida_tremble_frost
    frost.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_double,
                    C.c_double,C.c_int64,C.c_int64]
    frost.restype=C.c_bool
    duration,tremble=vida.MOVES["tremer"]
    # Independent row masks derived from v1.28 framebuf_ellipse fills.
    masks={(2,2):(3,5,5,5,3), (3,2):(3,7,7,7,3),
           (4,2):(5,7,9,7,5), (4,3):(5,7,9,9,9,7,5)}
    def puff(x,y,rx,ry,c):
        x,y,rx,ry=map(scope["ri"],(x,y,rx,ry))
        for j,rw in enumerate(masks[rx,ry]):
            rect(x-rw//2,y+j-ry,rw,1,c)
    scope["ell"]=puff
    checked=0
    for cx,head,half,step in ((43,19.2,28.96,1),(3,3,7.5,17),(79,64.5,7.5,17),(36,-8,2.1,19)):
        for ms in sorted(set(range(0,duration+2,step)) | {659,660,2759,2760,duration,duration+1}):
            for clock in (ms,ms+150):
                want=[0]*(w*h)
                active=ms<=duration and "frio" in tremble(ms/duration,ms).get("fx",())
                if active:
                    scope["_fx_depois"]("frio",dict(cx=cx,top=0,head=head,half=half),clock,ms,0)
                buf=(C.c_uint16*(w*h+2))()
                buf[0]=0x1234; buf[-1]=0x5678
                ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
                assert frost(ptr,w,h,cx,head,half,clock,ms)==active,(cx,head,half,clock,ms)
                assert [buf[0],buf[-1]]==[0x1234,0x5678]
                assert buf[1:-1]==want,(cx,head,half,clock,ms)
                checked+=1
    print(f"Tremble frost: {checked} original frames, phase and clipping cases")

    breath=lib.medve_vida_approach_breath
    breath.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_double,C.c_int64]
    breath.restype=C.c_bool
    duration,approach=vida.MOVES["chegarPerto"]
    class Sink:
        @staticmethod
        def pixel(x,y,c):
            if 0<=x<w and 0<=y<h:
                want[y*w+x]=c
    scope["_fb"]=Sink()
    scope["C"]=lambda c: (c[0]>>3)<<11 | (c[1]>>2)<<5 | (c[2]>>3)
    checked=0
    for cx,head,step in ((43,19.5,1),(3,-7.3,17),(79,64.5,17),(36,62,19)):
        for ms in sorted(set(range(0,duration+2,step)) | {1600,1601,2495,2496,duration,duration+1}):
            want=[0]*(w*h)
            active=ms<=duration and "bafo" in approach(ms/duration,ms).get("fx",())
            if active:
                scope["_fx_depois"]("bafo",dict(cx=cx,top=0,head=head,half=0),ms,ms,0)
            buf=(C.c_uint16*(w*h+2))()
            buf[0]=0x1234; buf[-1]=0x5678
            ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
            assert breath(ptr,w,h,cx,head,ms)==active,(cx,head,ms)
            assert [buf[0],buf[-1]]==[0x1234,0x5678]
            assert buf[1:-1]==want,(cx,head,ms)
            checked+=1
    print(f"Approach breath: {checked} original frames, pixel shapes and clipping cases")

    # Replay every active particle frame through the untouched source branch.
    dirt=lib.medve_vida_hide_dirt
    dirt.argtypes=[C.POINTER(C.c_uint16),C.c_size_t,C.c_size_t,C.c_int,C.c_int,C.c_int64]
    dirt.restype=C.c_bool
    duration,hide=vida.MOVES["esconder"]
    cases=0
    for cx,base,step in ((40,50,1),(4,5,11),(77,66,11)):
        for ms in range(0,duration+2,step):
            want=[0]*(w*h)
            active=ms<=duration and "terra" in hide(ms/duration,ms).get("fx",())
            if active:
                scope["_fx_depois"]("terra",dict(cx=cx,top=0,head=0,half=0),ms,ms,base)
            buf=(C.c_uint16*(w*h+2))()
            buf[0]=0x1234;buf[-1]=0x5678
            ptr=C.cast(C.byref(buf,2),C.POINTER(C.c_uint16))
            assert dirt(ptr,w,h,cx,base,ms)==active
            assert buf[0]==0x1234 and buf[-1]==0x5678
            assert buf[1:-1]==want,(cx,base,ms)
            cases+=1
    print(f"Hide dirt: {cases} original frames and clipping cases")
