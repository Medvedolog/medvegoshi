# N2U — Native ES3C28P scene and game top drawer

Scope: **Pip + Ryska**, 240x320 ILI9341 display, LVGL 9, genuine
source-based scenery adapted to each game's 220x176 RGB565 pet canvas.
This stage is not a full port of the historical MicroPython UI.

## What was ported

The source of truth is `desenho.py`:
`FASES` (lines 344-356), `ceu()`, `chao()`, `MENU_FUNDO=272`,
`_menu_es3()`, and the hardware-specific menu hit geometry.
`ports/es3c28p.py` provides the old sky-cache and frozen-scene design.

The native, host-testable `components/zoo_core/game_scene.c` includes the
six exact RGB palette triplets for the source-defined phases:
late night, dawn, day, sunset, twilight and night. It draws four sky bands,
stars, sun/moon, drifting clouds, distant mountains, near slopes, grass,
lake/ripples and grass tufts. The original 240x240 scene viewport is
mapped onto the 220x176 RGB565 character canvas, so the geometry is
adapted, **not pixel-identical** to the old full-screen drawing.

Each game's original native character renderer paints into its own canvas.
Transparent (RGB565 zero) pixels receive scene colors. Nonzero original
Pip eye art and Ryska colored sprite pixels are untouched. A separate
PSRAM-backed cache stores the background, updated at most every 400 ms
(2.5 Hz), while animal animation continues at its own rate. If the
background allocation fails, the pet still runs on black; the UI
does not crash or erase saves.

## The shared native LVGL drawer

`native/main/game_drawer.c` implements a reusable 240x272 LVGL
overlay on each game page. It reproduces the original menu tray's
dark plum palette and orange accents, with an explicit **«В игру»**
button. A visible `...` handle at the upper-right opens the sheet,
and a narrow transparent upper-edge touch area supports pull-down.
A short LVGL position animation completes the motion without
re-rendering pet or sky under the sheet. No large Python loop.

Real, wired menu actions:
- **В игру:** close and resume this pet without navigation.
- **Мои зверята:** save this pet if the fresh profile is enabled,
  then open the 14-pet catalogue.
- **Домой:** save this pet if possible, then open HOME.
- **Раньше / Дальше:** cycle the six scenery palettes and update the
  preview on returning to the game. The choice is session-only.

**Not implemented** (visibly disabled):
native ES8311 speaker control, actual Wi-Fi settings,
clock/accelerated gameplay modes and safe progress reset.
There are deliberately no active buttons for features that
would falsely claim the original settings have been ported.

The small upper-edge hit target and the upper-right handle do not
cover the game's main 220x176 canvas. The game timers stop image
redraw while the drawer is visible or sliding, but actual pet
state catches up to monotonic runtime when the game resumes.
Leaving through the drawer invokes the same checkpoint helper as
the dedicated «Назад»/«К зверятам» buttons. It never writes to the
other pet's NVS record.

## Verification

A new pure-C Linux test renders all six palettes, verifies
color differences, rejects invalid buffers and detects alpha
compositing mistakes. ESP-IDF CI compiles both LVGL pages and the
shared drawer. **Successful compilation is not a real touch test.**

Remaining hardware acceptance on ES3C28P:
1. Verify screen geometry, game label vs upper-right handle,
   source colors and RGB565 byte order.
2. Pull down, tap «В игру», reopen, navigate to zoo and HOME;
   confirm no stale overlay when returning.
3. Stress rapid drags and vertical swipe release at 115200 baud
   logging; verify no freezes, touches through scrim, or crashes.
4. Measure pet FPS/P95 latency while the drawer opens/closes;
   verify the canvas and sky remain visually frozen underneath.
5. Verify separate Pip and Ryska NVS saves across power cycles on
   the **approved fresh** partition layout only.

The old 14-animal Zoo UI, game HUD/needs, weather synching,
real wall clock, other 12 animal engines and CatWalk are
still incomplete. The legacy MicroPython tree has not been edited.

## Те же маршруты у общего Zoo

У 12 жителей общего Zoo есть эта же верхняя шторка. «В игру» закрывает
её, не меняет выбранного зверя и сохраняет активный режим «Сам».
«Мои зверята» и «Домой» сначала останавливают «Сам» и сохраняют
текущего зверя; существующая кнопка «Назад» остаётся. Смена сцены
меняет фон до повторного входа, не меняя часы или уход. Экран звезды
остаётся ночным. При открытой шторке не принимаются касания для обучения
или движения; незавершённый прыжок/серия касаний отменяется.

Хостовый контроллер проверяет сохранение и остановку нейросети при
выходе, отсутствие рисования/событий через шторку, отмену жестов
«Гуляшек» и восстановление обычных кнопок при смене зверя. Свайп и
геометрию со штатным тачем нужно проверить на ES3C28P.
