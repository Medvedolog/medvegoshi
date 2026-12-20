"""Generate an LVGL 9 A2 bitmap font from MedveGoshi's licensed OFL glyph spans.

Run on the BUILD HOST: python3 native/tools/gen_lvgl_font.py
No TTF, Pillow, or MicroPython is needed at run time. This uses the existing
Noto Sans Bold rasterized data in ports/v1_menu_font.py. Keep attribution and
the SIL OFL license with the distributed firmware.
"""
import importlib.util
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "ports/v1_menu_font.py"
DEST = ROOT / "native/main/medve_ru_font.c"
EXTRA = "Ёё«»—–…·"
GLYPHS = [chr(i) for i in range(32, 127)] + [
    chr(i) for i in range(0x410, 0x450)
] + list(EXTRA)

def generate(scale_num, scale_den, font_name):
    spec = importlib.util.spec_from_file_location("medve_existing_font", SRC)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    widths, offsets, spans = mod._BODY_WIDTHS, mod._BODY_OFFSETS, mod._BODY_SPANS
    assert len(widths) == len(GLYPHS)
    assert len(offsets) == 2 * (len(GLYPHS) + 1)
    bitmaps = bytearray()
    dsc = ["    {0}, /* glyph index zero reserved */"]
    for i, char in enumerate(GLYPHS):
        at = offsets[i * 2] | (offsets[i * 2 + 1] << 8)
        end = offsets[(i + 1) * 2] | (offsets[(i + 1) * 2 + 1] << 8)
        coords = {}
        while at < end:
            hi, lo = spans[at], spans[at + 1]
            y = hi >> 3
            x = ((hi & 1) << 4) | (lo >> 4)
            x -= mod._X_PAD
            alpha = (hi >> 1) & 3
            run = (lo & 15) + 1
            for xx in range(x, x + run):
                # Crisp binary pixels: no fuzzy half-covered Cyrillic.
                coords[(xx, y)] = 3 if alpha >= 2 else 0
            at += 2
        if coords:
            min_x = min(x for x, _ in coords)
            max_x = max(x for x, _ in coords)
            min_y = min(y for _, y in coords)
            max_y = max(y for _, y in coords)
            w, h = max_x - min_x + 1, max_y - min_y + 1
        else:
            min_x = min_y = 0
            w = h = 0
        pixels = [coords.get((min_x + x, min_y + y), 0)
                  for y in range(h) for x in range(w)]
        if scale_num != scale_den and w and h:
            sw = (w * scale_num + scale_den - 1) // scale_den
            sh = (h * scale_num + scale_den - 1) // scale_den
            pixels = [pixels[(y * scale_den // scale_num) * w + x * scale_den // scale_num]
                      for y in range(sh) for x in range(sw)]
            w, h = sw, sh
            min_x = min_x * scale_num // scale_den
            min_y = min_y * scale_num // scale_den
        start = len(bitmaps)
        for k in range(0, len(pixels), 4):
            chunk = pixels[k:k + 4]
            v = sum((p & 3) << (6 - j * 2) for j, p in enumerate(chunk))
            bitmaps.append(v)
        adv = (widths[i] * 4 * scale_num + scale_den // 2) // scale_den
        line_height = 20 * scale_num // scale_den
        assert adv <= 4095 and min_x >= -128 and w <= 255 and h <= 255
        ofs_y = line_height - min_y - h
        dsc.append(f"    {{.bitmap_index={start},.adv_w={adv},.box_w={w},"
                   f".box_h={h},.ofs_x={min_x},.ofs_y={ofs_y}}},"
                   f" /* U+{ord(char):04X} */")
    raw = ",\n".join(
        "    " + ", ".join(f"0x{v:02x}" for v in bitmaps[i:i+16])
        for i in range(0, len(bitmaps), 16)
    )
    cmaps = [
        "    {.range_start=32,.range_length=95,.glyph_id_start=1,"
        ".type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},",
        "    {.range_start=0x410,.range_length=64,.glyph_id_start=96,"
        ".type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},",
    ]
    for j, char in enumerate(EXTRA):
        cmaps.append(
            f"    {{.range_start=0x{ord(char):04X},.range_length=1,"
            f".glyph_id_start={160+j},.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},"
        )
    code = (
        "static const uint8_t glyph_bitmap[] = {\n" + raw + "\n};\n"
        "static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {\n"
        + "\n".join(dsc) + "\n};\n"
        "static const lv_font_fmt_txt_cmap_t cmaps[] = {\n"
        + "\n".join(cmaps) + "\n};\n"
        "static const lv_font_fmt_txt_dsc_t font_dsc = {\n"
        "    .glyph_bitmap=glyph_bitmap,.glyph_dsc=glyph_dsc,.cmaps=cmaps,\n"
        "    .cmap_num=" + str(len(cmaps)) +
        ",.bpp=2,.bitmap_format=LV_FONT_FMT_TXT_PLAIN,\n};\n"
        f"const lv_font_t {font_name} = {{\n"
        "    .get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,\n"
        "    .get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,\n"
        f"    .line_height={line_height},.base_line={4 * scale_num // scale_den},.dsc=&font_dsc,\n"
        "};\n"
    )
    if scale_num != scale_den:
        for symbol in ("glyph_bitmap", "glyph_dsc", "cmaps", "font_dsc"):
            code = re.sub(r"(?<![.\w])" + symbol + r"\b", symbol + "_touch", code)
    return code, len(bitmaps)


def main():
    base, base_bytes = generate(1, 1, "medve_ru_font")
    touch, touch_bytes = generate(5, 4, "medve_ru_touch_font")
    header = (
        "/* GENERATED BY native/tools/gen_lvgl_font.py; DO NOT EDIT.\n"
        " * Original Noto Sans Bold font: Copyright 2015 Google LLC.\n"
        " * Glyph data licensed under SIL Open Font License 1.1; see\n"
        " * ports/v1_menu_font.py and docs/FONT_LICENSE.md.\n"
        " */\n#include \"lvgl.h\"\n"
        "#ifdef ESP_PLATFORM\n#include \"sdkconfig.h\"\n#endif\n"
    )
    DEST.write_text(header + base + "#if CONFIG_MEDVE_NATIVE_AMOLED_V2\n" +
                    touch + "#endif\n", encoding="utf-8")
    print(f"Generated {DEST.relative_to(ROOT)}: {len(GLYPHS)} glyphs, "
          f"{base_bytes} bytes base and {touch_bytes} bytes V2 A2 bitmaps")
    for label in ("Играть", "Пип C-ядро", "Котик C", "Диагностика",
                  "Настройки", "Назад"):
        assert all(c in GLYPHS for c in label), label

if __name__ == "__main__":
    main()
