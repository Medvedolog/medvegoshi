/* N2 playable Pip-KeyPet upstream C maze on the ES3C28P touchscreen.
 * Borrow the existing Pip 220x176 RGB565 PSRAM canvas; only the LVGL
 * owner may call these functions. No IMU and no fake step counter.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* A real win and the optional pet care effect are separate results. */
typedef enum {
    MEDVE_PIP_MAZE_REWARD_NONE=0,
    MEDVE_PIP_MAZE_REWARD_ACCEPTED,
    MEDVE_PIP_MAZE_REWARD_ASLEEP,
    MEDVE_PIP_MAZE_REWARD_TIRED,
} medve_pip_maze_reward_t;

bool medve_pip_maze_screen_create(uint16_t *shared_canvas,
                                  lv_obj_t *return_screen,
                                  medve_pip_maze_reward_t (*won_once)(void));
bool medve_pip_maze_screen_open(uint32_t seed);
