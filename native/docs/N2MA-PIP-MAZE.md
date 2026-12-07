# N2 — Pip native Maze (source `maze.c`)

**Scope:** N2 full-native Pip gameplay, not a new experimental N4/N5 branch.

- Reuses the existing MIT Pip-KeyPet source `zoo/upstream/pip/ui/maze.c`
  and its `maze_new`, `maze_step`, `maze_done`, `maze_rects`. Physics,
  DFS maze generation, wall collision and friction are unchanged.
- `native/components/pip_core/pip_maze_native.c` is a C11 safety wrapper:
  valid grid/size bounds, normalized touchscreen axes, 80 ms maximum
  physical simulation delta and one-shot victory result.
- `native/main/pip_maze_screen.c` adds a Russian LVGL page on the
  ES3C28P. A touch on any of four on-screen arrow buttons accelerates
  the original ball; releasing the pointer stops the impulse. Controls
  work with FT6336, with no nonexistent IMU/step counter emulation.
- The maze shares the **existing** 220×176 RGB565 PSRAM face canvas,
  without allocating a second framebuffer. Pip face and maze paint only
  while their own LVGL screen is active. The maze redraws only after
  visible ball movement or victory.
- The original Pip screen button is now `Лабиринт`.
  Launching/aborting/restarting never changes `pet_t` or awards SNN
  rewards. Completing the maze **once** calls genuine `PET_PLAY` via
  `medve_pip_care_apply`; source fatigue refusal remains enforced.
  Only a successful resulting care action emits `JOGO_FIM` for the
  source-tagged Pip Cerebro LAB and dirties the existing Pip NVS save.
- Touch and gameplay run only on the sole LVGL task. UI timing is
  capped after stalls; there are no new audio, Flash, LittleFS,
  partition, runtime, or external game dependencies.

## Tests and open acceptance

`native/tests/test_pip_maze_native.c` compiles the original maze.c and
checks fixed-seed generation, graph connectivity across 60 seeds,
invalid input, deterministic start, 2000 alternating motion updates,
collision bounds and one-shot win. The workflow adds a source-level
UI reward/ownership wiring check. **Neither proves that touch, frame
time, canvas colors or audio are good on an ES3C28P.**

N1 hardware acceptance is **still blocked**. Before closing N2,
verify enter/back/restart, long holds, fast edge touches, playing while
Pip is exhausted/asleep, game victory exactly once, NVS before/after,
FPS, touch accuracy and Russian labels on a real ES3C28P. The rest of
the original Pip application remains to be audited and ported before
claiming full N2 parity. This source Maze stage does **not** close N2.
