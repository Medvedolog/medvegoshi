#!/usr/bin/env python3
"""Build and run actual production C action route and performance tests."""
from pathlib import Path
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[2]

def main():
    generator=ROOT/"native/tools/gen_snn_expression.py"
    subprocess.run([sys.executable,str(generator)],check=True)
    subprocess.run([sys.executable,str(generator),"--check"],check=True)
    source=ROOT/"native/components/snn_core"
    with tempfile.TemporaryDirectory(prefix="medve-route-") as raw:
        exe=Path(raw)/"neural-action-route-test"
        subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra",
                        "-Werror","-I",str(source),
                        str(ROOT/"native/tests/test_snn_action_route.c"),
                        str(source/"snn_action_route.c"),
                        str(source/"snn_auto_gate.c"),
                        str(source/"snn_expression.c"),
                        str(source/"snn_perf.c"),"-o",str(exe)],
                       check=True)
        subprocess.run([str(exe)],check=True)

if __name__=="__main__":
    main()
