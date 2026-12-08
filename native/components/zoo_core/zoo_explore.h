/* Local side-scrolling state from MicroPython main.py::atualizar_passeio.
 * One owner drives the clock and forwards touch samples. No LVGL or storage. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { MEDVE_EXPLORE_WIDTH=240, MEDVE_EXPLORE_COIN_CAP=32 };
enum { MEDVE_EXPLORE_JUMP=1, MEDVE_EXPLORE_AUTO=2, MEDVE_EXPLORE_COIN=4 };

typedef struct {
    int64_t last, last_step, last_tap, jump_at;
    int32_t offset, coins, world[MEDVE_EXPLORE_COIN_CAP];
    uint8_t count, taps[2];
    int8_t automatic, last_side, direction;
} medve_explore_t;

typedef struct {
    bool awake, held, blocked;
    int32_t x;
    int64_t pressed_at;
} medve_explore_input_t;

typedef unsigned (*medve_explore_gap_fn)(void *ctx); /* inclusive 50..110 */

void medve_explore_init(medve_explore_t *state, int64_t now);
bool medve_explore_tap(medve_explore_t *state, int64_t now, int32_t x);
bool medve_explore_step(medve_explore_t *state, int64_t now, const medve_explore_input_t *input,
                        medve_explore_gap_fn gap, void *ctx, unsigned *events);
int medve_explore_feet_delta(const medve_explore_t *state, int64_t now, bool awake);
