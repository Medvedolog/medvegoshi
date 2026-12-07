#!/usr/bin/env python3
"""Source Python Drives and climate vs production portable C; 1000 events.

C headers' state is compared after every mutation, including signed
mood floor division, hunger stress, sleeping, mature affection floor,
cold/warm weather, minute and reward updates, and clock-rollover.
"""
from pathlib import Path
import ctypes as ct
import random
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from companion import clima, drives as OriginalDrives

I16=ct.c_int16
I32=ct.c_int32
U32=ct.c_uint32

class NativeDrives(ct.Structure):
    _fields_=[
        ("values",I16*7),
        ("sleeping",ct.c_bool),
        ("interacted",ct.c_bool),
        ("affection_ever_60",ct.c_bool),
        ("minutes",U32),
        ("climate",I32*4)
    ]

def main():
    with tempfile.TemporaryDirectory(prefix="medve-drives-") as raw:
        src=ROOT/"native/components/snn_core"
        out=Path(raw)/"drives.so"
        subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                        "-fPIC","-shared","-I",str(src),
                        str(src/"snn_drives.c"),"-o",str(out)],check=True)
        c=ct.CDLL(str(out))
        c.medve_snn_drives_init.argtypes=[ct.POINTER(NativeDrives)]
        c.medve_snn_drives_add.argtypes=[
            ct.POINTER(NativeDrives),ct.c_int,I32]
        c.medve_snn_drives_add.restype=ct.c_bool
        c.medve_snn_drives_set_weather.argtypes=[
            ct.POINTER(NativeDrives),I32,ct.c_bool,I32]
        c.medve_snn_drives_minute.argtypes=[ct.POINTER(NativeDrives)]
        c.medve_snn_drives_minute.restype=ct.c_bool
        c.medve_snn_drives_reward.argtypes=[
            ct.POINTER(NativeDrives),I32]
        c.medve_snn_drives_reward.restype=ct.c_bool
        c.medve_snn_drives_get.argtypes=[
            ct.POINTER(NativeDrives),ct.c_int,ct.POINTER(I32)]
        c.medve_snn_drives_get.restype=ct.c_bool
        c.medve_snn_drives_encoder_values.argtypes=[
            ct.POINTER(NativeDrives),ct.POINTER(I32)]
        c.medve_snn_drives_encoder_values.restype=ct.c_bool

        py=OriginalDrives.Drives()
        d=NativeDrives()
        c.medve_snn_drives_init(ct.byref(d))
        rng=random.Random(0xB345DF1)

        def equal(where):
            assert list(d.values)==list(py.d),(where,"drive state")
            assert d.sleeping==py.dormindo,(where,"sleeping")
            assert d.interacted==py.interagiu,(where,"interacted")
            assert d.affection_ever_60==py.afeto_ja_60,(where,"mature")
            assert d.minutes==py._min,(where,"minute count")
            assert list(d.climate)==list(py.clima),(where,"climate")
            out=(I32*7)()
            assert c.medve_snn_drives_encoder_values(ct.byref(d),out)
            assert list(out)==py.para_rede(),(where,"neural inputs")
            for j in range(7):
                val=I32()
                assert c.medve_snn_drives_get(ct.byref(d),j,ct.byref(val))
                assert val.value==py.get(j),(where,"percentage",j)

        equal("init")
        weather_names=[None,"sol","nublado","chuva","tempestade"]
        for i in range(1000):
            if i%7==0:
                weather=weather_names[(i//7)%5]
                temp=rng.choice([None,-9,7,15,22,37])
                py.clima=clima.efeito(weather,temp)
                idx=clima.indice(weather)
                c.medve_snn_drives_set_weather(
                    ct.byref(d),-1 if idx is None else idx,
                    temp is not None,0 if temp is None else temp)
            if i%13==0:
                py.dormindo=bool((i//13)%2)
                d.sleeping=py.dormindo
            if i%3==0:
                idx=rng.randrange(7)
                amount=rng.randint(-250,250)
                py._soma(idx,amount)
                assert c.medve_snn_drives_add(ct.byref(d),idx,amount)
            if i%4==0:
                R=rng.choice([-30,-15,-4,0,6,9,25])
                py.recompensa(R)
                assert c.medve_snn_drives_reward(ct.byref(d),R)
            py.minuto()
            assert c.medve_snn_drives_minute(ct.byref(d))
            equal(i)
        assert not c.medve_snn_drives_add(ct.byref(d),7,100)
        assert not c.medve_snn_drives_reward(ct.byref(d),20000)
        equal("invalid")
    print("OK: 1000 original Drives minutes, signed climate, event "
          "rewards, warm/cold weather, sleep and affection floor = C")

if __name__=="__main__":
    main()
