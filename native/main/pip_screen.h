#pragma once

#include <stdbool.h>
#include "lvgl.h"

/* Pip native LVGL page using original MIT Pip-KeyPet pet.c, face.c,
 * the 46 original mood profiles adapted to 220x176 RGB565, optional
 * NVS persistence on the verified fresh-install partition map, and
 * experimental (opt-in) ES8311 voice. The complete upstream app,
 * hardware accelerometer reactions and GUI have NOT been ported.
 * All public calls run on the sole LVGL owner task after lv_init().
 */
bool medve_pip_screen_create(lv_obj_t *screen);
void medve_pip_screen_open(void);
/* Return to this LVGL screen on exit. NULL returns to HOME. */
void medve_pip_screen_open_with_back(lv_obj_t *back_screen);
