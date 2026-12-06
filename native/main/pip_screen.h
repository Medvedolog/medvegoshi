#pragma once

#include <stdbool.h>
#include "lvgl.h"

/* A native, ephemeral interactive preview using the original Pip-KeyPet
 * pet.c + face.c. This is NOT a complete or persistent Pip application.
 * Must be called from the single LVGL task, after lv_init().
 */
bool medve_pip_screen_create(lv_obj_t *screen);
void medve_pip_screen_open(void);
