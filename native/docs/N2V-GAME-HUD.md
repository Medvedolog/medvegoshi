# N2V — Native game HUD, ES3C28P

The original MicroPython layout (`desenho.py::hud_pet`) has four compact
meters on a plum tray. The original source palettes are retained, and
the upper game scenery and top drawer remain unchanged.

Both native games have an identical 31px HUD tray at screen
Y=221..251, with action buttons now placed at Y=256..288 and a back
button at Y=290..318. This preserves touch spacing on the 240x320
ILI9341 while keeping the 220x176 pet canvas and mood/status label
visible. The drawer remains over the top of the game; its own LVGL
screen overlays are not part of the HUD.

The portable `components/zoo_core/pet_hud.c` reads the real native
Pip-KeyPet `pet_t` values: food, fun, energy and love, converting floats
to bounded 0..100 integers. The display is **read-only**, never mutates
or saves pet data, and updates LVGL bars only when the rounded values
change. Valid and invalid inputs are host-tested (including NaN,
infinite numbers and extreme values).

**Important semantic difference:** MicroPython's fourth indicator is
`saude` (health), but the native `pet_t` currently has **no health
or illness statistic**. Therefore the fourth gauge is clearly called
`Ласка` and shows the actual `pet.love`. We do not synthesize health
or treat affectionate state as medical health. Once the full Zoo model
is ported, a genuine independent health variable can be added to a
versioned persistence record, with explicit migration tests.

Physical visual/touch acceptance on ES3C28P remains pending.
