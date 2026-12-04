"""Build the Windows application/shortcut icon from Bjorni's original art.

The atlas first 52x56 cell is the original 'idle' frame, not a redrawing.
Only the icon background, padding and nearest-neighbour scaling are added.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "zoo/assets/bjorni-poses.png"


def render(source=SOURCE):
    with Image.open(source) as source_image:
        atlas = source_image.convert("RGBA")
    if atlas.size != (416, 336):
        raise ValueError("Unexpected Bjorni atlas: expected 8x6 cells of 52x56")
    sprite = atlas.crop((0, 0, 52, 56))
    box = sprite.getchannel("A").getbbox()
    if box is None:
        raise ValueError("First Bjorni animation frame is empty")
    sprite = sprite.crop(box)
    im = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    draw = ImageDraw.Draw(im)
    draw.rounded_rectangle((7, 7, 248, 248), radius=52,
                           fill=(252, 240, 218, 255),
                           outline=(106, 65, 51, 255), width=7)
    size = int(min(194 / sprite.width, 198 / sprite.height) * 1)
    target = (max(1, sprite.width * size), max(1, sprite.height * size))
    # Integer NEAREST zoom protects the palette/eyes from interpolation.
    sprite = sprite.resize(target, Image.Resampling.NEAREST)
    im.alpha_composite(sprite, ((256 - target[0]) // 2, (256 - target[1]) // 2))
    return im


def build(source, out, preview=None):
    picture = render(source)
    out = Path(out)
    out.parent.mkdir(parents=True, exist_ok=True)
    picture.save(out, format="ICO", sizes=((16,16), (24,24), (32,32),
                                            (48,48), (64,64), (128,128),
                                            (256,256)))
    if preview:
        picture.save(preview, format="PNG")
    return out


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source", type=Path, default=SOURCE)
    p.add_argument("--output", type=Path, default=ROOT / "build/windows/bjorni.ico")
    p.add_argument("--preview", type=Path)
    args = p.parse_args()
    print(build(args.source, args.output, args.preview))
