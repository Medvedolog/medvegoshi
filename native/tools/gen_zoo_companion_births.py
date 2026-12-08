#!/usr/bin/env python3
"""Generate clean source-exact Rede births for the shared native Zoo."""
import argparse
from pathlib import Path
import re
from gen_snn_lab_birth import content

ROOT = Path(__file__).resolve().parents[2]
# Stable, distinct Native seeds. Retain the already shipped Karamelka seed.
BIRTHS = {
    "capi": 53124, "elefante": 53125, "pato": 53126, "polvo": 53127,
    "calopsita": 53128, "cachorro": 53129, "gato": 53130, "et": 53131,
    "sapinho": 53132, "girafa": 53133, "bjorni": 53134, "fennec": 53135,
}

def generate():
    roster = (ROOT / "native/components/zoo_core/zoo_catalog.c").read_text(encoding="utf-8")
    shared = re.findall(r'\{"([a-z]+)",\s*"[^"]+",\s*false\}', roster)
    if shared != list(BIRTHS) or len(set(BIRTHS.values())) != len(shared):
        raise ValueError("Births must match shared Zoo IDs exactly, with distinct seeds")
    result = []
    total = 0
    for actor, seed in BIRTHS.items():
        name = f"zoo_birth_{actor}"
        block = content(seed, name)
        total += int(re.search(r"_BYTES = (\d+)", block).group(1))
        result.append(block)
    if total > 512 * 1024:
        raise ValueError(f"Zoo birth data exceeds its 512 KiB allocation: {total}")
    result.append("static const zoo_birth_t zoo_births[] = {")
    for actor, seed in BIRTHS.items():
        name = f"zoo_birth_{actor}"
        result.append(f'    {{"{actor}", {seed}u, {name}, sizeof {name}}},')
    result.append("};\n")
    return "\n".join(result), total

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    source, size = generate()
    if not args.output.is_file() or args.output.read_text(encoding="utf-8") != source:
        args.output.write_text(source, encoding="utf-8")
    print(f"OK: {len(BIRTHS)} distinct source-native Zoo births; {size} bytes of flash data")
