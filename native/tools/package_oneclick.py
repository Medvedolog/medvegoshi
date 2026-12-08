"""Issue the dedicated install assets, to be frozen inside the same-run EXE."""
import argparse
import json
from pathlib import Path
import re

from package_combined_zoo_bench import ENABLED
from package_fresh_lab import checked_components

FILES = {"bootloader": "bootloader.bin",
         "partitions": "partition-table.bin",
         "ota_0": "medvegoshi_native.bin"}


def package(commit, config, bootloader, table, app, out):
    if re.fullmatch(r"[a-f0-9]{40}", commit) is None:
        raise ValueError("Invalid source commit")
    raw = config.read_text(encoding="utf-8")
    rows = re.findall(r"^CONFIG_MEDVE_NATIVE_(\w+)=(.*)$", raw, re.M)
    if (len(dict(rows)) != len(rows)
            or dict(rows) != dict.fromkeys(ENABLED | {"FRESH_AUTO_BLANK"}, "y")
            or 'CONFIG_IDF_TARGET="esp32s3"' not in raw.splitlines()
            or "CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y" not in raw.splitlines()):
        raise ValueError("Unsafe one-click sdkconfig")
    images = dict(zip(FILES, (p.read_bytes() for p in (bootloader, table, app))))
    components = checked_components(images)
    # ESP-IDF appends the logging reset/newline after the token.
    if any(token not in images["ota_0"] for token in (
            b"MEDVE_ONECLICK_STORAGE_READY", b"MEDVE_ONECLICK_STORAGE_FAILED")):
        raise ValueError("Automatic storage initialization missing in the app")
    out.mkdir(parents=True)
    for k, name in FILES.items():
        (out / name).write_bytes(images[k])
    meta = {"commit": commit, "board": "lcdwiki-es3c28p", "profile": "native-oneclick-16m",
            "sha256": {FILES[k]: components[k]["sha256"] for k in FILES}}
    (out / "oneclick.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--commit", required=True)
    for name in ("config", "bootloader", "table", "app", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    package(**vars(parser.parse_args()))
