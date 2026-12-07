#!/usr/bin/env python3
"""Compile ORIGINAL 100 source actions -> (movement,speech,sound) in C.

Runs at build configuration time, never on ESP32-S3. Changes in source
are propagated mechanically and checked by host parity tests.
"""
import argparse
import json
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from companion import actions as A, expressao as E
OUT=ROOT/"native/components/snn_core/snn_expression_catalog.inc"

def cstr(value):
    return "NULL" if value is None else json.dumps(
        value,ensure_ascii=False)

def generate():
    assert len(A.CATALOGO)==100
    expected=[entry[0] for entry in A.CATALOGO]
    assert set(expected)==set(E.EXPRESSAO)
    lines=[
        "/* AUTO-GENERATED from original companion/expressao.py;",
        " * do not edit or commit this file. */",
        "static const medve_snn_expression_t original_expression_table[] = {",
    ]
    for name in expected:
        expr=E.EXPRESSAO[name]
        assert isinstance(expr,tuple) and len(expr)==3
        assert all(x is None or isinstance(x,str) for x in expr)
        lines.append("    {"+", ".join(cstr(x) for x in (name,*expr))+"},")
    lines.extend(["};",""])
    return "\n".join(lines)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--check",action="store_true")
    args=p.parse_args()
    expected=generate()
    if args.check:
        if not OUT.exists() or OUT.read_text(encoding="utf-8")!=expected:
            p.exit(1,"Generated expression catalogue is stale\n")
    else:
        OUT.parent.mkdir(parents=True,exist_ok=True)
        OUT.write_text(expected,encoding="utf-8")
    print("OK: 100 original C action -> movement/speech/sound entries")

if __name__=="__main__":
    main()
