#!/usr/bin/env python3
"""Exercise the actual portable FT6336 lab adapter with C11 host tests."""
from pathlib import Path
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[2]

def main():
    src=ROOT/"native/components/snn_core"
    with tempfile.TemporaryDirectory(prefix="medve-lab-sensor-") as raw:
        exe=Path(raw)/"sensor-test"
        subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                        "-I",str(src),"-I",str(ROOT/"native/main"),
                        str(ROOT/"native/tests/test_snn_lab_sensor.c"),
                        str(src/"snn_lab_sensor.c"),"-o",str(exe)],
                       check=True)
        subprocess.run([str(exe)],check=True)
    print("OK: actual FT6336 single-owner sensor adapter, "
          "30/60s sliding window, touch regions, unknown readings")

if __name__=="__main__":
    main()
