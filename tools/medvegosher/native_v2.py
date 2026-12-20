"""Embed and install the verified, full-game AMOLED V2 kit only."""
import argparse
from pathlib import Path

from tools.medvegosher import native_v1 as common

BOARD = "waveshare-amoled-18-v2"
ARCHIVE, PIN = common.ARCHIVE, common.PIN


def load_bundled(root):
    return common.load_bundled(root, revision="V2")


def install(device, kit, destination, confirm_erase, report=print, *, stage=None,
            skip_backup=False):
    return common.install(device, kit, destination, confirm_erase, report,
                          revision="V2", stage=stage, skip_backup=skip_backup)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("digest")
    parser.add_argument("--source-commit", required=True)
    parser.add_argument("--embed", required=True, type=Path)
    args = parser.parse_args()
    digest = common.normalized_digest(args.digest, "V2")
    blob = common._read_bounded(args.archive, common.ZIP_MAX)
    kit = common._parse_kit(blob, digest, args.source_commit, revision="V2")
    args.embed.mkdir(parents=True, exist_ok=False)
    (args.embed / ARCHIVE).write_bytes(blob)
    (args.embed / PIN).write_text(digest + "\n", encoding="ascii")
    print(f"AMOLED V2 full-game kit validated: {kit.commit}")


if __name__ == "__main__":
    main()
