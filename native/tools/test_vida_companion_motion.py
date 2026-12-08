#!/usr/bin/env python3
"""Compare geometry of the six rendered autonomous moves with source Vida."""
from pathlib import Path
import ctypes as C
import sys
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
import vida

class Pose(C.Structure):
    _fields_=[(s,C.c_double) for s in ("dx","dy","sx","sy")]+[("flip",C.c_bool)]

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
    for i,name in enumerate(("pular","dancar","girar","comemorar","tremer","rir")):
        duration, original=vida.MOVES[name]
        assert lib.medve_vida_cue_duration(i)==duration
        p=Pose()
        for ms in range(duration+1):
            o=original(ms/duration,ms)
            assert lib.medve_vida_cue_pose(i,ms,C.byref(p))
            for field,neutral in (("dx",0),("dy",0),("sx",1),("sy",1)):
                assert abs(getattr(p,field)-o.get(field,neutral))<1e-10,(name,ms,field)
            assert p.flip==(o.get("flip",1)<0),(name,ms,"flip")
            total+=1
        assert not lib.medve_vida_cue_pose(i,duration+1,C.byref(p))
    print(f"Zoo 'Сам' movement geometry: {total} source-matched time points, 6 motions")
