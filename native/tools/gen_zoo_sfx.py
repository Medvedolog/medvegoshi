#!/usr/bin/env python3
"""Build a quiet mono PCM bank for the ES3C28P speaker test."""
from pathlib import Path
import math
import struct
import sys

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from ports.es3c28p_soundbank import MELODIES

def raw_clip(name):
    raw=(ROOT/"sons"/(name+".raw")).read_bytes()
    assert 0<len(raw)<=16000*4 and len(raw)%4==0
    frames=list(struct.iter_unpack("<hh",raw))
    assert all(l==r for l,r in frames), "expected original dual mono"
    # Preserve the shape and duration; 1/8 gain and a 2 ms edge taper.
    return [int(l*min(32,i,len(frames)-1-i)/256) for i,(l,_r) in enumerate(frames)]

def jump_clip():
    output=[]
    sine=[int(4096*math.sin(math.tau*i/64)) for i in range(64)]
    for hz,ms in MELODIES["pulo"]:
        count=ms*16
        phase=0
        for i in range(count):
            at,rem=divmod(phase*64,16000)
            v=sine[at]+(sine[(at+1)%64]-sine[at])*rem//16000
            output.append(v*min(64,i,count-1-i)//64)
            phase=(phase+hz)%16000
    return output

def main(dst):
    out=["/* Generated from repository audio assets. 16 kHz, mono, PCM16. */"]
    for name,clip in (("jump",jump_clip()),("auto",raw_clip("clique")),("coin",raw_clip("moeda"))):
        assert clip[0]==clip[-1]==0 and max(map(abs,clip))<=4096
        out.append(f"static const int16_t zoo_{name}[]={{")
        out.extend("    "+",".join(map(str,clip[i:i+16]))+"," for i in range(0,len(clip),16))
        out.append("};")
    Path(dst).write_text("\n".join(out)+"\n")

if __name__=="__main__":
    main(sys.argv[1])
