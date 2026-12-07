#!/usr/bin/env python3
"""Real Python-derived births and CAPB saves vs compiled native C owner.

Two independent source seeds, fresh/learned CAPB, robust CRC/CSR checks,
single 8-bit-capable allocation, forced OOM and complete cleanup.
No ESP32 hardware or VFS mutations: every file is under tempdir.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from companion import placa  # noqa: E402
from companion.export_birth import export_live  # noqa: E402
from companion.cerebro import Cerebro  # noqa: E402

def main():
    with tempfile.TemporaryDirectory(prefix="medve-snn-birth-") as raw:
        temp=Path(raw)
        gen=ROOT/"native/tools/gen_snn_birth.py"
        actions=ROOT/"native/tools/gen_snn_actions_catalog.py"
        subprocess.run([sys.executable,str(actions)],check=True)
        for seed in (1,1337):
            dest=temp/f"birth-{seed}.mbi"
            subprocess.run(
                [sys.executable,str(gen),"--seed",str(seed),
                 "--output",str(dest)],check=True
            )
            subprocess.run(
                [sys.executable,str(gen),"--seed",str(seed),
                 "--output",str(dest),"--check"],check=True
            )
        # A manually exported profile FROM THE LIVE SOURCE RUNTIME
        # must match the generator when the network is just born.
        # This is the safe route when CPython and MicroPython RNG differ.
        original_network=Cerebro(1)
        manual=temp/"manual-birth-1.mbi"
        assert export_live(original_network,str(manual))==len(
            (temp/"birth-1.mbi").read_bytes())
        assert manual.read_bytes()==(temp/"birth-1.mbi").read_bytes()
        # Even after learning starts, export reads the ORIGINAL birth
        # weights and fixed recurrent CSR, never mutated live synapses.
        original_network.rede.w_ih[0]+=16
        original_network.rede.w_ho[0]+=1
        learned_export=temp/"learned-manual-birth-1.mbi"
        assert export_live(original_network,str(learned_export))==len(
            manual.read_bytes())
        assert learned_export.read_bytes()==manual.read_bytes()
        # Existing destination and stage cannot be overwritten.
        try:
            export_live(original_network,str(manual))
            raise AssertionError("manual exporter overwrote a profile")
        except OSError:
            pass
        stranded=temp/"stranded.mbi"
        (temp/"stranded.mbi.tmp").write_bytes(b"partial")
        try:
            export_live(original_network,str(stranded))
            raise AssertionError("manual exporter overwrote a staged file")
        except OSError:
            pass
        assert (temp/"stranded.mbi.tmp").read_bytes()==b"partial"

        # Original MicroPython-compatible writer is the sole source
        # of expected CAPB bytes and its exact original offsets.
        original=temp/"original"
        original.mkdir()
        one=Cerebro(1)
        assert placa.gravar(one,1784000123,str(original)+"/")==52402
        initial=original/"brain.bak"
        fresh=temp/"fresh.bin"
        fresh.write_bytes((original/"brain.bin").read_bytes())

        one.rede.w_ih[8]+=16
        one.rede.w_ho[20]+=7
        one.rede.th_h[3]+=30
        one.relogio.w[71]=-155
        one.drives.d[0]+=10
        one.drives.dormindo=True
        one.drives.afeto_ja_60=True
        one.rec.n[27]=123
        one.vezes[4]=71
        one.vezes_ontem[8]=94
        one.idade_s=43210
        one.ticks_rodados=2500
        assert placa.gravar(one,1784000555,str(original)+"/")==52402
        learned=original/"brain.bin"
        assert initial.read_bytes()==fresh.read_bytes()

        other=temp/"other"
        other.mkdir()
        two=Cerebro(1337)
        assert placa.gravar(two,1784000999,str(other)+"/")==52402

        src=ROOT/"native/components/snn_core"
        items=(
            "snn_owner.c","snn_birth.c","brain_codec.c",
            "snn_kernel.c","snn_runtime.c","snn_encoder.c",
            "snn_learning.c","snn_clock.c","snn_drives.c",
            "snn_actions.c","snn_reward.c","snn_cerebro.c"
        )
        exe=temp/"snn-owner-host"
        subprocess.run([
            "cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
            "-I",str(src),
            str(ROOT/"native/tests/test_snn_owner.c"),
            *[str(src/name) for name in items],
            "-o",str(exe)
        ],check=True)
        subprocess.run([
            str(exe),str(temp/"birth-1.mbi"),
            str(fresh),str(learned),str(temp/"birth-1337.mbi"),
            str(other/"brain.bin")
        ],check=True)
        # Also compile the ACTUAL ESP-IDF PSRAM adapter against a fake
        # esp_heap_caps implementation and verify SPIRAM-only requests.
        psram=temp/"snn-psram-host"
        subprocess.run([
            "cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
            "-I",str(ROOT/"native/tests"),
            "-I",str(ROOT/"native/main"),
            "-I",str(src),
            str(ROOT/"native/tests/test_snn_psram.c"),
            str(ROOT/"native/main/snn_psram.c"),
            *[str(src/name) for name in items],
            "-o",str(psram)
        ],check=True)
        subprocess.run([str(psram),str(temp/"birth-1.mbi")],
                       check=True)
    print("OK: MBI1 seed-exact native neural birth and learned "
          "CAPB v1 import/export are equal to genuine Python")

if __name__=="__main__":
    main()
