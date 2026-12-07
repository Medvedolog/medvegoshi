/* N2: direct original Pip-KeyPet maze.c physics, with ESP32 input bounds.
 * Pure C11; no LVGL, FreeRTOS, filesystem, neural rewards, or fake IMU.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "maze.h"

typedef struct {
    maze_t maze;
    bool started;
    bool completed;
    uint32_t ticks;
} medve_pip_maze_t;

/* Level is 2..MAZE_MAX; size is in logical pixels, 96..240.
 * Refusal leaves the previous game intact. */
bool medve_pip_maze_begin(medve_pip_maze_t *game, int cells,
                          float side, uint32_t seed);

/* Original maze_step uses px/s^2; input axes are normalized [-1,1]
 * from the touchscreen. delta seconds is bounded to prevent tunneling
 * after UI pause or when the screen is inactive.
 * True only on FIRST newly completed frame. Rewards belong to caller.
 */
bool medve_pip_maze_tick(medve_pip_maze_t *game, float x_axis,
                         float y_axis, float dt_seconds);
void medve_pip_maze_cancel(medve_pip_maze_t *game);
