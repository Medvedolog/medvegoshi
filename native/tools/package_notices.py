"""Generate attribution bundled with the Native firmware and installer."""
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def make_notices():
    source = (ROOT / "ports/v1_menu_font.py").read_text(encoding="utf-8")
    notice = source.split("# Original font:", 1)[1].split(
        "# Physical cell heights", 1)[0].strip()
    ofl = "Original font:" + notice.replace("\n# ", "\n").replace("\n#\n", "\n\n")
    if "SIL OPEN FONT LICENSE Version 1.1" not in ofl or "DISCLAIMER" not in ofl:
        raise ValueError("Missing complete font notice")
    sections = [
        ("MedveGoshi", (ROOT / "LICENSE").read_text(encoding="utf-8")),
        ("Pip-KeyPet", (ROOT / "zoo/upstream/pip/LICENSE").read_text(encoding="utf-8")),
        ("Noto Sans Bold raster glyphs", ofl),
        ("Kenney audio", (ROOT / "sons/LICENCA-kenney.txt").read_text(encoding="utf-8")),
        ("Project credits and artwork", (ROOT / "CREDITOS.md").read_text(encoding="utf-8")),
    ]
    return "\n\n".join(f"=== {name} ===\n{body.strip()}" for name, body in sections) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.parse_args().out.write_text(make_notices(), encoding="utf-8")
