/* N2 playable Pip-KeyPet upstream C maze on the ES3C28P touchscreen.
 * Borrow the existing Pip 220x176 RGB565 PSRAM canvas; only the LVGL
 * owner may call these functions. No IMU and no fake step counter.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

bool medve_pip_maze_screen_create(uint16_t *shared_canvas,
                                  lv_obj_t *return_screen,
                                  void (*won_once)(void));
bool medve_pip_maze_screen_open(uint32_t seed);
