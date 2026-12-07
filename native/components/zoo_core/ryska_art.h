/* Native rendering of the ORIGINAL Ryska geometry (no Python at runtime).
 * Pure C11; call from the GUI owner task on a RGB565 canvas. Does not
 * allocate, perform I/O or touch saved pet state.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    RYSKA_IDLE, RYSKA_BLINK, RYSKA_GREETING, RYSKA_EAT_OPEN,
    RYSKA_EAT_CLOSED, RYSKA_JUMP_HIGH, RYSKA_JUMP_LOW,
    RYSKA_WALK_LEFT, RYSKA_WALK_RIGHT, RYSKA_ASLEEP, RYSKA_SAD,
    RYSKA_SURPRISED, MEDVE_RYSKA_FRAME_COUNT
} medve_ryska_frame_t;

bool medve_ryska_render(uint16_t *pixels, int width, int height,
                        medve_ryska_frame_t frame);
