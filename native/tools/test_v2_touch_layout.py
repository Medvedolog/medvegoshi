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


maze = (MAIN / "pip_maze_screen.c").read_text(encoding="utf-8")
assert '[i],12+i*87,309,83,66,' in maze
assert 12 + 3*87 + 83 <= 368 and 309 + 66 <= 383
assert 383 + 60 <= 448 and 190 + 166 <= 368
for label in ("Назад", "Заново", "Веди шар к зелёному углу"):
    assert width(label) < (344 if label.startswith("Веди") else 156)
for code in ("PRESSED", "RELEASED", "PRESS_LOST"):
    assert f"lv_obj_add_event_cb(obj,action,LV_EVENT_{code},arg)" in maze

for pw, ph in ((240,264),(344,363)):
    # Display-space contacts stay inside the unchanged game coordinate space.
    assert (pw-1)*240//pw == 239 and (ph-1)*264//ph == 263
    assert min((x+1)*pw//240-x*pw//240 for x in range(239)) > 0
assert 8+363<=380 and 380+62<=448
feedback = (MAIN / "touch_layout.h").read_text(encoding="utf-8")
assert "LV_PART_MAIN | LV_STATE_PRESSED" in feedback
assert "lv_obj_set_style_shadow_width(button, 0" in feedback
print("V2 maze navigation, arcade mapping and clear pressed state OK")
diag = (MAIN / "board_diag_ui.inc").read_text(encoding="utf-8")
assert "36+78*(int)(i/2),68" in diag and "lv_obj_set_width(row,164)" in diag
assert 36+78*3+68 <= 363 and 363+64 <= 448 and 375+64 <= 448
for text in ("Диагностика","Питание","Микрофон","Отразить по X"):
    assert width(text) < (154 if text in ("Питание","Микрофон") else 334)
print("V2 diagnostic touch targets fit")
