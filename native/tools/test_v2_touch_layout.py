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
    pat = r'\bbutton\((screen|page|actions),\s*"([^"]+)",\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),'
    targets = []
    for parent, label, x, y, w, h in re.findall(pat, "\n".join(blocks)):
        x, y, w, h = map(int, (x, y, w, h))
        assert x >= 0 and y >= 0 and x + w <= (336 if parent == "actions" else 368), label
        assert y + h <= (392 if parent == "actions" else 448), label
        assert h >= (72 if parent == "actions" else 48 if parent == "page" else 64)
        assert w >= 78, label
        assert width(label) <= w - 10, (label, width(label), w - 10)
        for container, peer, px, py, pw, ph in targets:
            if container == parent:
                assert x + w <= px or px + pw <= x or y + h <= py or py + ph <= y, (label, peer)
        targets.append((parent, label, x, y, w, h))
    assert len(targets) == count, (file, len(targets), count)
    if file == "zoo_game_screen.c":
        scroll = [target for target in targets if target[0] == "actions"]
        assert len(scroll) == 9
        viewport_x, viewport_y = map(int, re.search(
            r"lv_obj_set_pos\(actions,(\d+),(\d+)\)", text).groups())
        viewport_w, viewport_h = map(int, re.search(
            r"lv_obj_set_size\(actions,(\d+),(\d+)\)", text).groups())
        assert viewport_x + viewport_w <= 368 and viewport_y + viewport_h <= 448
        assert max(y + h for _, _, _, y, _, h in scroll) > viewport_h
        assert all(y+h <= viewport_y for parent, _, _, y, _, h in targets if parent == "page")
        assert "lv_obj_set_scroll_dir(actions,LV_DIR_VER)" in text
        assert "LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_SCROLL_ON_FOCUS" in text


assert_touch_targets("pip_screen.c", 5)
assert_touch_targets("ryska_screen.c", 4)
assert_touch_targets("zoo_game_screen.c", 11)
for line in ("Коснись яйца, чтобы согреть", "Сытость 100   Радость 100",
             "Энергия 100   Здоровье 100", "Край: идти · Тап: прыжок"):
    assert width(line) < 344, line
assert width("Будить") < 98
assert width("Лабиринт") < 109
picker = (MAIN / "zoo_ui.c").read_text(encoding="utf-8")
assert "lv_obj_set_size(item,322,72)" in picker
assert 'make_button(list,"Сюрприз",322,72,' in picker
print("V2 layout: 20 controls fit, Zoo actions scroll, navigation stays fixed")
