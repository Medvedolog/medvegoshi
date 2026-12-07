#!/usr/bin/env python3
"""N2 original upstream Pip maze gameplay: static UI wiring guard.
This checks policy and source integration, not the physical touchscreen.
"""
from pathlib import Path
root = Path(__file__).resolve().parents[2]
screen = (root/"native/main/pip_screen.c").read_text(encoding="utf-8")
maze_ui = (root/"native/main/pip_maze_screen.c").read_text(encoding="utf-8")
core = (root/"native/components/pip_core/pip_maze_native.c").read_text(encoding="utf-8")
pip_cmake = (root/"native/components/pip_core/CMakeLists.txt").read_text(encoding="utf-8")
main_cmake = (root/"native/main/CMakeLists.txt").read_text(encoding="utf-8")
upstream = (root/"zoo/upstream/pip/ui/maze.c").read_text(encoding="utf-8")
tz = (root/"docs/MEDVEGOSHI-NATIVE-MIGRATION-TZ.md").read_text(encoding="utf-8")

for token in (
    "maze_new(&next.maze,cells,side,seed)",
    "maze_step(&game->maze,ax*1400.0f,ay*1400.0f,dt)",
    "maze_done(&game->maze)",
    "dt>0.08f",
    "game->completed=true",
): assert token in core, token
assert "depth-first" in upstream and "BOUNCE" in upstream
assert '"${PIP_SRC}/maze.c"' in pip_cmake
assert '"pip_maze_native.c"' in pip_cmake
assert '"pip_maze_screen.c"' in main_cmake
assert 'medve_pip_maze_screen_create(pixels,pip_page,maze_won)' in screen
assert 'medve_pip_maze_screen_open(' in screen
assert 'button(screen, "Лабиринт"' in screen
assert 'if(pet.energy<pet_tune.play_tired)' in screen
assert 'if(pet.asleep)' in screen

open_pos=screen.index("static void on_play(")
before=screen.rfind("static medve_pip_maze_reward_t maze_won(",0,open_pos)
after=screen.index("static void on_face_tap(",open_pos)
assert before>=0 and after>open_pos
win=screen[before:open_pos]
launch=screen[open_pos:after]
win_tokens = (
    "pet_update(&pet,sim_now,0)",
    "if(pet.asleep)return MEDVE_PIP_MAZE_REWARD_ASLEEP;",
    "if(!care_action(MEDVE_PIP_CARE_PLAY,",
    "return MEDVE_PIP_MAZE_REWARD_TIRED;",
    "MEDVE_EVENT_JOGO_FIM",
    "return MEDVE_PIP_MAZE_REWARD_ACCEPTED;",
)
win_positions = [win.index(token) for token in win_tokens]
assert win_positions == sorted(win_positions)
assert 'care_action(MEDVE_PIP_CARE_PLAY,' in launch # exhausted refusal only
assert 'medve_snn_lab_pet_event(' not in launch
assert 'medve_pip_maze_screen_open(' in launch
assert 'if(pet.energy<pet_tune.play_tired)' in launch

for token in (
    "medve_pip_maze_tick(&game,",
    "if(victory)",
    "? on_victory() : MEDVE_PIP_MAZE_REWARD_NONE",
    'case MEDVE_PIP_MAZE_REWARD_ACCEPTED: status="Готово! Пип доволен."',
    'case MEDVE_PIP_MAZE_REWARD_ASLEEP: status="Готово! Пип спит."',
    'case MEDVE_PIP_MAZE_REWARD_TIRED: status="Готово! Пип устал."',
    "medve_pip_maze_cancel(&game)",
    "lv_screen_load(back_page)",
    "LV_EVENT_PRESSED",
    "LV_EVENT_RELEASED",
    "LV_EVENT_PRESS_LOST",
    "lv_obj_invalidate(maze_canvas)",
):
    assert token in maze_ui,token
assert 'if(victory)' in maze_ui
assert "if(!ready||lv_screen_active()!=maze_page" in maze_ui
assert maze_ui.index("if(victory)") < maze_ui.index("? on_victory()")
assert maze_ui.index("? on_victory()") < maze_ui.index("lv_label_set_text(maze_status,status)")
assert 'lv_canvas_set_buffer(maze_canvas,surface,WIDTH,HEIGHT,' in maze_ui
assert 'surface=shared_canvas;' in maze_ui
assert "nvs_set" not in maze_ui and "esp_partition_write" not in maze_ui
assert "N2 — Pip full native" in tz
print("OK: source Pip maze physics, single PSRAM buffer, no reward on launch/abort, touch controls")
