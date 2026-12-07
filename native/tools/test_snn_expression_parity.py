#!/usr/bin/env python3
"""Check all 100 original behavioral expression mappings against compiled C."""
import ctypes as ct
from pathlib import Path
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from companion import actions as A, expressao as E

class Item(ct.Structure):
    _fields_=[("name",ct.c_char_p),("movement",ct.c_char_p),
              ("speech",ct.c_char_p),("sound",ct.c_char_p)]

def text(x):
    return None if x is None else x.decode("utf-8")

def main():
    gen=ROOT/"native/tools/gen_snn_expression.py"
    subprocess.run([sys.executable,str(gen)],check=True)
    subprocess.run([sys.executable,str(gen),"--check"],check=True)
    with tempfile.TemporaryDirectory(prefix="medve-expression-") as raw:
        src=ROOT/"native/components/snn_core"
        out=Path(raw)/"expr.so"
        subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                        "-fPIC","-shared","-I",str(src),
                        str(src/"snn_expression.c"),"-o",str(out)],check=True)
        lib=ct.CDLL(str(out))
        lib.medve_snn_expression_get.argtypes=[ct.c_size_t,ct.POINTER(Item)]
        lib.medve_snn_expression_get.restype=ct.c_bool
        for index,entry in enumerate(A.CATALOGO):
            data=Item()
            assert lib.medve_snn_expression_get(index,ct.byref(data))
            result=(text(data.name),text(data.movement),
                    text(data.speech),text(data.sound))
            assert result==(entry[0],*E.EXPRESSAO[entry[0]]),(index,result)
        assert not lib.medve_snn_expression_get(100,ct.byref(Item()))
    print("OK: all 100 original movement/speech/sound mappings match C")

if __name__=="__main__":
    main()
