"""Verify complete ES3C28P application and compile every source with mpy-cross."""
import argparse
import hashlib
import subprocess
import tempfile
import zipfile
from pathlib import Path
from ports.package_es3c28p_app import APP_FILES
from ports.es3c28p_soundbank import RAW_NAMES, MAX_RAW_BYTES
from ports.package_amoled_v1_app import STATUS_NAME, SUMS_NAME, MAX_FILE_BYTES
from ports.v1_bundle_guard import verify_files

def verify_archive(path, mpy_cross=None):
    audio = {"sons/" + name + ".raw" for name in RAW_NAMES}
    expected = {target for _, target in APP_FILES} | audio | {STATUS_NAME, SUMS_NAME}
    with zipfile.ZipFile(path) as archive:
        infos = archive.infolist()
        if (len(infos) != len(expected) or
                {i.filename for i in infos} != expected or
                any(i.file_size > MAX_FILE_BYTES or
                    (i.filename in audio and
                     (i.file_size == 0 or i.file_size > MAX_RAW_BYTES or
                      i.file_size % 4))
                    for i in infos)):
            raise ValueError("Invalid archive membership or sizes")
        index = archive.read(SUMS_NAME)
        digest = hashlib.sha256(index).hexdigest()
        paths = [line.split("  ", 1)[-1] for line in index.decode().splitlines()]
        if len(paths) != len(expected)-1 or set(paths) != expected-{SUMS_NAME}:
            raise ValueError("Application index is incomplete")
        verify_files(digest, lambda name, mode: archive.open(name, "r"),
                     required_entry="es3_game_app.py")
        if mpy_cross:
            with tempfile.TemporaryDirectory() as work:
                compiler = Path(mpy_cross).resolve(strict=True)
                for name in sorted(expected):
                    if name.endswith(".py"):
                        target = Path(work)/name
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(archive.read(name))
                        subprocess.run([str(compiler), "-march=xtensawin",
                                        "-s", name, "-o", str(Path(work)/"test.mpy"),
                                        str(target)], check=True)
    return digest

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive")
    p.add_argument("--mpy-cross")
    p.add_argument("--firmware")
    args = p.parse_args()
    digest = verify_archive(args.archive, args.mpy_cross)
    if args.firmware and digest.encode() not in Path(args.firmware).read_bytes():
        raise SystemExit("Native binary does not contain paired app SHA")
    print(digest)
