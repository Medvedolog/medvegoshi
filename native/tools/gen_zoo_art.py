#!/usr/bin/env python3
"""Bake original bundled Python Zoo art into transparent RGB565 C runs.

Only host Python is used. Draw source coordinates at the original 1x logical
resolution; no platform font, Pillow, image resizing, or device-only imports.
The small raster implements the drawing operations used by original
desenho.py. Its integer rasterization may differ by a pixel from framebuf
hardware ports; it does not claim ESP32 rendering parity.
"""
import argparse
from itertools import groupby
from math import isqrt
from pathlib import Path
import sys
import types

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "native/components/zoo_core/zoo_art_data.inc"
WIDTH, HEIGHT, CENTER, FEET = 240, 284, 120, 205
TRANSPARENT = -1
MAX_BYTES = 896 * 1024
PORTRAIT_SIDE, PORTRAIT_BG = 28, 0x1909  # RGB565 tile, fixed dark backing
STAGES = ("adulto", "filhote", "idoso")
IDS = ("capi", "elefante", "pato", "polvo", "calopsita", "cachorro", "gato",
       "et", "sapinho", "pip", "girafa", "bjorni", "ryska", "fennec")
POSES = (
    ("IDLE", "normal", "sorriso", False, "still", 0),
    ("BLINK", "fechados", "sorriso", False, "still", 0),
    ("HAPPY", "feliz", "sorriso", False, "greeting", 115),
    ("SAD", "triste", "triste", False, "still", 0),
    ("ASLEEP", "fechados", "dormindo", False, "asleep", 0),
    ("EAT", "normal", "aberta", False, "eating", 155),
    ("SURPRISED", "susto", "o", False, "jump", 115),
    ("SICK", "triste", "triste", True, "hungry", 0),
)


class Raster:
    def __init__(self, _buf, width, height, fmt):
        self.width = width
        self.height = height
        self.pixels = [TRANSPARENT if fmt == 2 else 0] * (width * height)

    def pixel(self, x, y, color=None):
        if 0 <= x < self.width and 0 <= y < self.height:
            offset = y * self.width + x
            if color is None:
                return self.pixels[offset]
            self.pixels[offset] = color
        return None

    def fill_rect(self, x, y, w, h, color):
        left, right = max(0, x), min(self.width, x + w)
        if left >= right or h <= 0:
            return
        row = [color] * (right - left)
        for j in range(max(0, y), min(self.height, y + h)):
            self.pixels[j * self.width + left:j * self.width + right] = row

    def fill(self, color):
        self.fill_rect(0, 0, self.width, self.height, color)

    def hline(self, x, y, w, color):
        self.fill_rect(x, y, w, 1, color)

    def vline(self, x, y, h, color):
        self.fill_rect(x, y, 1, h, color)

    def rect(self, x, y, w, h, color, fill=False):
        if w <= 0 or h <= 0:
            return
        if fill:
            return self.fill_rect(x, y, w, h, color)
        self.hline(x, y, w, color)
        self.hline(x, y + h - 1, w, color)
        self.vline(x, y, h, color)
        self.vline(x + w - 1, y, h, color)

    def line(self, x, y, x1, y1, color):
        dx, dy = abs(x1 - x), -abs(y1 - y)
        sx, sy = (1 if x < x1 else -1), (1 if y < y1 else -1)
        error = dx + dy
        while True:
            self.pixel(x, y, color)
            if x == x1 and y == y1:
                return
            twice = 2 * error
            if twice >= dy:
                error += dy
                x += sx
            if twice <= dx:
                error += dx
                y += sy

    def ellipse(self, x, y, rx, ry, color, fill=False, mask=15):
        if rx < 0 or ry < 0:
            raise ValueError("invalid ellipse radius")
        if ry == 0:
            if mask & 9:
                self.hline(x, y, rx + 1, color)
            if mask & 6:
                self.hline(x-rx, y, rx + 1, color)
            return
        # Masks follow framebuf quadrant flags: upper R/L, lower L/R.
        for sign, right, left in ((-1, 1, 2), (1, 8, 4)):
            extent = rx
            for dy in range(ry + 1):
                y1 = y + sign * dy
                next_x = isqrt(rx * rx * (ry * ry - dy * dy) // (ry * ry))
                if fill:
                    if mask & right:
                        self.hline(x, y1, next_x+1, color)
                    if mask & left:
                        self.hline(x-next_x, y1, next_x+1, color)
                else:
                    if mask & right:
                        self.hline(x+next_x, y1, max(next_x, extent-1)-next_x+1, color)
                    if mask & left:
                        self.hline(x-max(next_x, extent-1), y1, max(next_x, extent-1)-next_x+1, color)
                extent = next_x

    def poly(self, x, y, coords, color, fill=False):
        points = [(x + a, y + b) for a, b in zip(coords[::2], coords[1::2])]
        if len(points) < 3:
            return
        edges = tuple(zip(points, points[1:] + points[:1]))
        if fill:
            for j in range(max(0, min(p[1] for p in points)),
                           min(self.height, max(p[1] for p in points) + 1)):
                crossings = []
                for (ax, ay), (bx, by) in edges:
                    if ay > by:
                        ax, ay, bx, by = bx, by, ax, ay
                    if ay <= j < by:
                        crossings.append(ax + (bx-ax) * (j-ay) // (by-ay))
                crossings.sort()
                for l, r in zip(crossings[::2], crossings[1::2]):
                    self.hline(l, j, r - l + 1, color)
        for (ax, ay), (bx, by) in edges:
            self.line(ax, ay, bx, by, color)

    def text(self, *_):
        # Actual bundled animals do not invoke text while drawing their art.
        raise RuntimeError("Zoo art attempted to use framebuffer text")


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def source():
    sys.path.insert(0, str(ROOT))
    framebuf = types.ModuleType("framebuf")
    framebuf.FrameBuffer = Raster
    framebuf.MONO_HLSB = 1
    framebuf.RGB565 = 2
    hw = types.ModuleType("hw")
    hw.W, hw.H, hw.cor = WIDTH, HEIGHT, rgb565
    sys.modules["framebuf"], sys.modules["hw"] = framebuf, hw
    import desenho
    from zoo import registry
    if tuple(desenho.ELENCO) != IDS or tuple(registry.ELENCO) != IDS:
        raise ValueError("bundled Zoo IDs changed; update the native art contract")
    for pet in registry.ANIMALS:
        if not registry.renderer(pet):
            raise ValueError("missing bundled source renderer: " + pet)
    # Filesystem skins are deliberately not imported into firmware.
    desenho.zoo_sprites.draw = lambda *a, **k: None
    original_capi = desenho.capi

    def no_fallback(*_):
        raise RuntimeError("bundled Zoo plugin failed and fell back to Capi")

    desenho.capi = no_fallback
    assert desenho._FUNCS["capi"] is original_capi
    return desenho


def crop(pixels):
    drawn = tuple(divmod(i, WIDTH) for i, c in enumerate(pixels) if c != TRANSPARENT)
    if not drawn:
        raise ValueError("empty animal")
    y0, x0 = (min(a) for a in zip(*drawn))
    y1, x1 = (max(a) for a in zip(*drawn))
    if not (0 < x0 <= x1 < WIDTH-1 and 0 < y0 <= y1 < HEIGHT-1):
        raise ValueError("original animal reached raster edge")
    return x0, y0, x1-x0+1, y1-y0+1


def encode(pixels):
    result = bytearray()
    for color, matches in groupby(pixels):
        left = sum(1 for _ in matches)
        while left:
            n = min(left, 127)
            left -= n
            if color == TRANSPARENT:
                result.append(128 | n)
            elif 0 <= color <= 65535:
                result.extend((n, color & 255, color >> 8))
            else:
                raise ValueError("invalid native RGB565 word")
    return bytes(result)


def digest565(pixels):
    # Transparency hashes to the host test's fixed background.
    h = 2166136261
    for px in pixels:
        h = ((h ^ (0x1234 if px < 0 else px)) * 16777619) & 0xFFFFFFFF
    return h


def portrait(pixels):
    """Fit the entire silhouette, nearest-neighbor and no device resampling."""
    x0, y0, w, h = crop(pixels)
    size = PORTRAIT_SIDE - 2
    major = max(w, h)
    tw, th = max(1, (size*w+major//2)//major), max(1, (size*h+major//2)//major)
    padx, pady = (PORTRAIT_SIDE-tw)//2, (PORTRAIT_SIDE-th)//2
    out = [PORTRAIT_BG] * (PORTRAIT_SIDE**2)
    for y in range(th):
        for x in range(tw):
            sy, sx = (2*y+1)*h//(2*th), (2*x+1)*w//(2*tw)
            value = pixels[(y0+sy)*WIDTH+x0+sx]
            if value != TRANSPARENT:
                out[(pady+y)*PORTRAIT_SIDE+padx+x] = value
    if sum(c != PORTRAIT_BG for c in out) < 30:
        raise ValueError("portrait is empty or too small")
    return tuple(out)


def generate():
    drawing = source()
    table, hashes, data, reused, portraits = [], [], bytearray(), {}, []
    def record(raster):
        x, y, w, h = crop(raster.pixels)
        pixels = (raster.pixels[(y+j)*WIDTH+x+i] for j in range(h) for i in range(w))
        rle = encode(pixels)
        off = reused.get(rle)
        if off is None:
            reused[rle] = off = len(data)
            data.extend(rle)
        return (off, len(rle), x-CENTER, y-FEET, w, h), digest565(raster.pixels)

    for pet in IDS:
        stages, expected = [], []
        for stage in STAGES:
            row, row_hashes = [], []
            for name, eyes, mouth, sick, motion, when in POSES:
                raster = Raster(None, WIDTH, HEIGHT, 2)
                drawing.usar(raster)
                drawing.personagem(pet, CENTER, FEET, eyes, mouth, sick,
                                   fase=stage, motion=(motion, when))
                if stage == STAGES[0] and name == "IDLE":
                    portraits.append(portrait(raster.pixels))
                frame, hash_value = record(raster)
                row.append(frame)
                row_hashes.append(hash_value)
            if len(set(row_hashes)) < 3:
                raise ValueError(f"{pet}: fewer than three recognizable {stage} poses")
            stages.append(row)
            expected.append(row_hashes)
        table.append(stages)
        hashes.append(expected)
    if len(set(row[0][0] for row in hashes)) != len(IDS):
        raise ValueError("two different animals have identical idle art")
    special = []
    for crack in (False, True):
        raster = Raster(None, WIDTH, HEIGHT, 2)
        drawing.usar(raster)
        drawing.ovo(CENTER, FEET, racha=crack)
        special.append(record(raster))
    raster = Raster(None, WIDTH, HEIGHT, 2)
    drawing.usar(raster)
    # The real pet name is rendered by LVGL in the screen title.
    drawing._medir_texto_jogo = lambda _: None
    drawing.texto = lambda *_: None
    drawing.estrela_nome("")
    # Preserve the source shape but translate the sky anchor into the 116px canvas.
    shifted = Raster(None, WIDTH, HEIGHT, 2)
    shifted.pixels[69 * WIDTH:] = raster.pixels[:(HEIGHT - 69) * WIDTH]
    special.append(record(shifted))
    if len(data) > MAX_BYTES:
        raise ValueError(f"Zoo art {len(data)} exceeds {MAX_BYTES} bytes")
    yield "/* Generated from desenho.py and bundled Zoo face modules; do not commit. */"
    yield f"/* {len(IDS)} animals, {len(POSES)} poses each in {len(STAGES)} stages, {len(data)} data bytes. */"
    yield "#ifdef MEDVE_ZOO_ART_TEST_HASHES"
    yield "static const uint32_t zoo_art_golden_hashes[][3][MEDVE_ZOO_ART_POSE_COUNT] = {"
    for pet, row in zip(IDS, hashes):
        yield "    {" + ", ".join("{" + ", ".join(f"UINT32_C(0x{v:08x})" for v in poses) + "}" for poses in row) + f"}}, /* {pet} */"
    yield "};"
    yield "static const uint32_t zoo_art_special_hashes[] = {" + ", ".join(f"UINT32_C(0x{h:08x})" for _, h in special) + "};"
    yield "#else"
    yield "static const uint8_t zoo_art_rle[] = {"
    for i in range(0, len(data), 24):
        yield "    " + ", ".join(f"0x{v:02x}" for v in data[i:i+24]) + ","
    yield "};"
    yield "static const medve_zoo_art_actor_t zoo_art_actors[] = {"
    for pet, row in zip(IDS, table):
        yield f'    {{"{pet}", {{'
        for stage, poses in zip(STAGES, row):
            yield "      { /* " + stage + " */"
            for pose, frame in zip(POSES, poses):
                yield ("        {" + ", ".join(str(v) for v in frame) +
                       "}, /* " + pose[0] + " */")
            yield "      },"
        yield "    }},"
    yield "};"
    yield "static const medve_zoo_art_frame_t zoo_art_special[] = {"
    for frame, _ in special:
        yield "    {" + ", ".join(str(v) for v in frame) + "},"
    yield "};"
    if len(set(portraits)) != len(IDS):
        raise ValueError("missing or duplicate picker portraits")
    yield f"_Static_assert(MEDVE_ZOO_PORTRAIT_SIDE == {PORTRAIT_SIDE}, \"portrait geometry\");"
    yield "_Alignas(4) static const uint16_t zoo_picker_portraits[][MEDVE_ZOO_PORTRAIT_SIDE*MEDVE_ZOO_PORTRAIT_SIDE] = {"
    for pet, thumbnail in zip(IDS, portraits):
        yield "    { /* " + pet + " */"
        for i in range(0, len(thumbnail), PORTRAIT_SIDE):
            yield "        " + ", ".join(f"0x{v:04x}" for v in thumbnail[i:i+PORTRAIT_SIDE]) + ","
        yield "    },"
    yield "};"
    yield "#endif"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--output", type=Path, default=OUT)
    args = parser.parse_args()
    content = "\n".join(generate()) + "\n"
    if args.check:
        if not args.output.is_file() or args.output.read_text(encoding="utf-8") != content:
            raise SystemExit("Stale Zoo art: rerun gen_zoo_art.py")
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(content, encoding="utf-8")
    print(content.splitlines()[1], "verified" if args.check else "generated")


if __name__ == "__main__":
    main()
