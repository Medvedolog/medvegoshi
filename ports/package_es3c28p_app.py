"""Build a deterministic ES3C28P game ZIP from the exact same main/Zoo files.
Host-side packaging only; no boot.py or main.py is put on the device.
"""
import argparse
import hashlib
import os
from pathlib import Path
from ports import package_amoled_v1_app as v1
from ports.es3c28p_soundbank import RAW_NAMES, MAX_RAW_BYTES

EXTRA = ("ports/es3c28p.py", "ports/es3c28p_audio.py",
         "ports/es3c28p_audio_feeder.py",
         "ports/es3c28p_launch.py", "ports/es3c28p_home.py",
         "ports/es3c28p_games.py", "ports/es3c28p_typography.py",
         "ports/es3c28p_soundbank.py", "ports/es3c28p_pip_entry.py",
         "ports/es3c28p_pip_full.py")
APP_FILES = tuple((src, "es3_game_app.py" if dst == "v1_game_app.py" else dst)
                  for src, dst in v1.APP_FILES) + tuple((p, p) for p in EXTRA)
STATUS = ("MedveGoshi LCDWIKI ES3C28P 2.8 IPS - hardware display/touch confirmed; audio unverified.\n"
          "Source app only. No main.py, boot.py or automatic installer.\n"
          "Backup factory firmware first and use a paired native BIN.\n")

def package_app(source, output):
    source = Path(source).resolve(strict=True)
    output = Path(output)
    if output.suffix.lower() != ".zip" or os.path.lexists(output):
        raise ValueError("Output must be a new .zip file")
    contents, total = {}, 0
    for original, target in APP_FILES:
        v1._validate_entry(original, target)
        if target in contents:
            raise ValueError("Duplicate archive path")
        data = v1._read(source, original)
        total += len(data)
        if total > v1.MAX_PAYLOAD_BYTES:
            raise ValueError("Application exceeds size limit")
        contents[target] = data
    # Bundle only reviewed CC0 Kenney originals. No recursive extraction,
    # optional Pixabay downloads, or user-provided/non-redistributable audio.
    for name in RAW_NAMES:
        relative = "sons/" + name + ".raw"
        path = v1._regular_file(source, relative)
        size = path.stat().st_size
        if not 0 < size <= MAX_RAW_BYTES or size % 4:
            raise ValueError("Invalid bundled PCM asset: " + relative)
        data = path.read_bytes()
        if len(data) != size:
            raise ValueError("PCM asset changed while packaging")
        if relative in contents:
            raise ValueError("Duplicate bundled audio path")
        total += len(data)
        if total > v1.MAX_PAYLOAD_BYTES:
            raise ValueError("App plus audio exceeds bundle size limit")
        contents[relative] = data
    contents[v1.STATUS_NAME] = STATUS.encode()
    contents[v1.SUMS_NAME] = "".join(
        hashlib.sha256(contents[name]).hexdigest() + "  " + name + "\n"
        for name in sorted(contents)).encode("ascii")
    payload = v1._archive(contents)
    with output.open("xb") as handle:
        handle.write(payload)
    return hashlib.sha256(payload).hexdigest()

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    print(package_app(args.source, args.output), args.output)
