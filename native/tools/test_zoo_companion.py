#!/usr/bin/env python3
"""Exercise the actual Zoo adapter, original brain, and fresh-only CAPB backend."""
from pathlib import Path
import os
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]

def run(args):
    subprocess.run(args,cwd=ROOT,check=True)

def main():
    with tempfile.TemporaryDirectory(prefix="medve-zoo-comp-") as raw:
        temp=Path(raw)
        from gen_zoo_companion_births import BIRTHS
        for directory in (*BIRTHS,"pip","ryska"):
            (temp/directory).mkdir()
        for tool in ("gen_snn_actions_catalog.py","gen_snn_expression.py"):
            run([sys.executable,f"native/tools/{tool}"])
        run([sys.executable,"native/tools/gen_zoo_companion_births.py",
             "--output",str(temp/"snn_zoo_births.inc")])
        core=ROOT/"native/components/snn_core"
        sources=[str(p) for p in sorted(core.glob("*.c"))]
        run([*shlex.split(os.environ.get("CC","cc")),"-std=c11","-O2","-Wall",
             "-Wextra","-Werror","-I",str(core),"-I",str(temp),
             "native/tests/test_zoo_companion.c",*sources,"-lm",
             "-o",str(temp/"test_zoo_companion")])
        run([str(temp/"test_zoo_companion"),str(temp)])
        fake=ROOT/"native/tests/fake_zoo_companion"
        run([*shlex.split(os.environ.get("CC","cc")),"-std=c11","-O2","-Wall",
             "-Wextra","-Werror","-I",str(core),"-I",str(temp),"-I",str(fake),
             '-DBRAIN_ROOT="'+str(temp/"worker-brains")+'"',
             "native/tests/test_zoo_companion_service.c",*sources,"-lm",
             "-o",str(temp/"test_zoo_companion_service")])
        run([str(temp/"test_zoo_companion_service")])

if __name__=="__main__":
    main()
