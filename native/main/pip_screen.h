#pragma once

#include <stdbool.h>
#include "lvgl.h"

/* Pip native LVGL page using original MIT Pip-KeyPet pet.c, face.c,
 * the 46 original mood profiles adapted to 220x176 RGB565, optional
 * NVS persistence on the verified fresh-install partition map, and
 * experimental (opt-in) ES8311 voice. The complete upstream app,
 * The original Pip maze.c has a touchscreen-controlled native page.\n * Hardware accelerometer reactions and the remaining upstream GUI have NOT been ported.
 * All public calls run on the sole LVGL owner task after lv_init().
 */
bool medve_pip_screen_create(lv_obj_t *screen);
void medve_pip_screen_open(void);
/* Return to this LVGL screen on exit. NULL returns to HOME. */
void medve_pip_screen_open_with_back(lv_obj_t *back_screen);

/* One-shot LAB-only visual cue, called from the LVGL owner task after
 * a manual user interaction. Never calls pet_event or marks NVS dirty. */
#include "snn_action_route.h"
bool medve_pip_screen_preview(const medve_snn_route_t *route);

/* N4 experimental visual-only auto-mimicry and immediate cancellation.
 * The caller must enforce lab provenance/cooldown; this layer only
 * refuses to overwrite a real interaction or active drawer. */
bool medve_pip_screen_auto_preview(const medve_snn_route_t *route);
void medve_pip_screen_clear_neural_preview(void);
