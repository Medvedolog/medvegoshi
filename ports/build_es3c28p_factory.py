"""Compose one ES3C28P factory flash image with MicroPython and LittleFS2.

The 16MiB file is written at flash address 0x0 and contains:
0x000000..0x1fffff: MicroPython bootloader/partitions/app (padded 0xff)
0x200000..0xffffff: LittleFS2 /vfs with complete game, Zoo, main.py home.
Factory install erases existing user saves; backup existing flash first.
No flashing or contact with a device is done by this script.
"""
import argparse
import hashlib
from pathlib import Path
import zipfile

from ports.verify_es3c28p_bundle import verify_archive

FLASH_SIZE = 0x1000000
VFS_OFFSET = 0x200000
VFS_SIZE = FLASH_SIZE - VFS_OFFSET
BLOCK_SIZE = 4096
MAX_FIRMWARE_SIZE = VFS_OFFSET
BOOT_MAIN = "ports/es3c28p_main.py"
FORBIDDEN = ("config.json", "wifi.json", "capi.json", "brain.bin",
             "brain.bak", "boot.py", "main.py")


def _make_folder(fs, filename, known):
    parts = filename.split("/")[:-1]
    current = ""
    for part in parts:
        current += "/" + part
        if current not in known:
            fs.mkdir(current)
            known.add(current)


def build_image(app, firmware, source, output):
    app = Path(app)
    firmware = Path(firmware)
    source = Path(source).resolve(strict=True)
    output = Path(output)
    if output.suffix != ".bin" or output.exists():
        raise ValueError("Factory output must be a new .bin")
    # Refuse unexpected zip files, duplicate paths and mismatched SHA index.
    digest = verify_archive(app)
    fw = firmware.read_bytes()
    if not 0 < len(fw) <= MAX_FIRMWARE_SIZE:
        raise ValueError("Native combined MicroPython image overlaps VFS")
    if digest.encode("ascii") not in fw:
        raise ValueError("Firmware and application digest are not paired")
    main = (source / BOOT_MAIN).read_bytes()
    if not main or len(main) > 32768:
        raise ValueError("Invalid home menu boot entry")

    try:
        from littlefs import LittleFS
    except ImportError as exc:
        raise RuntimeError("Host build requires pinned littlefs-python") from exc
    fs = LittleFS(block_size=BLOCK_SIZE, block_count=VFS_SIZE // BLOCK_SIZE)
    folders = set()
    with zipfile.ZipFile(app, "r") as z:
        names = z.namelist()
        if any(name in FORBIDDEN or name.startswith("/") or ".." in name.split("/")
               for name in names):
            raise ValueError("Forbidden bundled device data / autostart")
        for filename in sorted(names):
            _make_folder(fs, filename, folders)
            data = z.read(filename)
            with fs.open("/" + filename, "wb") as file:
                file.write(data)
        with fs.open("/main.py", "wb") as file:
            file.write(main)
        # Re-read from the actual LittleFS image, not the source folder.
        for filename in names:
            with fs.open("/" + filename, "rb") as file:
                if hashlib.sha256(file.read()).digest() != hashlib.sha256(z.read(filename)).digest():
                    raise RuntimeError("LittleFS read-back mismatch: " + filename)
        with fs.open("/main.py", "rb") as file:
            if file.read() != main:
                raise RuntimeError("Home autostart read-back mismatch")
    image = bytes(fs.context.buffer)
    if len(image) != VFS_SIZE:
        raise ValueError("LittleFS image size does not match vfs partition")
    # The partition is *raw* LittleFS2, not FAT and not IDF WL-FAT.
    with output.open("xb") as file:
        file.write(fw)
        file.write(b"\xff" * (VFS_OFFSET - len(fw)))
        file.write(image)
    if output.stat().st_size != FLASH_SIZE:
        raise RuntimeError("Factory flash image must be exactly 16MiB")
    return {
        "factory": output.name,
        "factory_sha256": hashlib.sha256(output.read_bytes()).hexdigest(),
        "firmware_sha256": hashlib.sha256(fw).hexdigest(),
        "app_index_sha256": digest,
        "vfs_type": "raw_littlefs2",
        "vfs_offset": VFS_OFFSET,
        "vfs_bytes": VFS_SIZE,
        "files": len(names) + 1,
        "factory_install_erases_previous_user_data": True,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--app", required=True)
    parser.add_argument("--firmware", required=True)
    parser.add_argument("--source", default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    import json
    print(json.dumps(build_image(args.app, args.firmware, args.source, args.output), indent=2))


if __name__ == "__main__":
    main()
