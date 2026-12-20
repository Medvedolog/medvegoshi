"""Check label widths and non-overlapping V2 touch targets from real C declarations."""
import re
from pathlib import Path

from gen_lvgl_font import GLYPHS, generate

MAIN = Path(__file__).resolve().parents[1] / "main"
generated, _ = generate(5, 4, "test")
adv = dict(zip(GLYPHS, map(int, re.findall(r"\.adv_w=(\d+)", generated)), strict=True))


def width(line):
    return sum((adv[char] + 8) // 16 for char in line)


def assert_touch_targets(file, count):
    text = (MAIN / file).read_text(encoding="utf-8")
    blocks = re.findall(r"#if CONFIG_MEDVE_NATIVE_AMOLED_V2\n(.*?)(?:#else|#endif)",
                        text, flags=re.S)
    pat = r'\bbutton\((?:screen, )?"([^"]+)",\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),'
    targets = []
    for label, x, y, w, h in re.findall(pat, "\n".join(blocks)):
        x, y, w, h = map(int, (x, y, w, h))
        assert x >= 0 and y >= 0 and x + w <= 368 and y + h <= 448, label
        assert h >= 48 and w >= 78, label
        assert width(label) <= w - 10, (label, width(label), w - 10)
        for peer, px, py, pw, ph in targets:
            assert x + w <= px or px + pw <= x or y + h <= py or py + ph <= y, (label, peer)
        targets.append((label, x, y, w, h))
    assert len(targets) == count, (file, len(targets), count)


assert_touch_targets("pip_screen.c", 5)
assert_touch_targets("ryska_screen.c", 4)
assert_touch_targets("zoo_game_screen.c", 11)
for line in ("Коснись яйца, чтобы согреть", "Сытость 100   Радость 100",
             "Энергия 100   Здоровье 100", "Край: идти · Тап: прыжок"):
    assert width(line) < 344, line
assert width("Будить") < 98
assert width("Лабиринт") < 109
print("V2 layout: 20 button bounds and labels, long egg and stats lines OK")
