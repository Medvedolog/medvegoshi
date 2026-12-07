#!/usr/bin/env python3
"""Check the C catalogue against the actual Python source registry."""
import ast
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
source = ast.parse((ROOT / "zoo/registry.py").read_text(encoding="utf-8"))
builtins = None
for node in source.body:
    if isinstance(node, ast.Assign) and any(
        isinstance(t, ast.Name) and t.id == "BUILTINS" for t in node.targets
    ):
        builtins = ast.literal_eval(node.value)
assert builtins is not None, "Original Zoo registry missing"

expected = [(entry[0], entry[1], False) for entry in builtins]
for pet_id in ("pip", "girafa", "bjorni", "ryska", "fennec"):
    info = json.loads(
        (ROOT / "zoo/animals" / pet_id / "manifest.json").read_text(encoding="utf-8")
    )
    assert info["id"] == pet_id
    expected.append((pet_id, info["name_ru"], pet_id in ("pip", "ryska")))

catalogue = (ROOT / "native/components/zoo_core/zoo_catalog.c").read_text(
    encoding="utf-8"
)
pattern = re.compile(
    r'\{\s*"([a-z][a-z0-9_]*)",\s*"([^"]+)",\s*(true|false)\s*\}'
)
actual = [(id_, name, ready == "true") for id_, name, ready in pattern.findall(catalogue)]
assert len(expected) == 14, len(expected)
assert actual == expected, f"Native Zoo diverged:\n{actual!r}\n{expected!r}"
print("Native Zoo matches 9 builtins + 5 manifests (14/14)")
