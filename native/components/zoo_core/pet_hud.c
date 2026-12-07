/* Pure C, host-testable HUD adapter: no LVGL, heap or side effects. */
#include "pet_hud.h"
#include <math.h>

static uint8_t percent(float value)
{
    if (!isfinite(value) || value <= 0.0f) return 0;
    if (value >= 1.0f) return 100;
    return (uint8_t)(value * 100.0f + 0.5f);
}

bool medve_pet_hud_read(const pet_t *state, medve_pet_hud_t *out)
{
    if (!state || !out) return false;
    medve_pet_hud_t snapshot = {
        .food = percent(state->food),
        .fun = percent(state->fun),
        .energy = percent(state->energy),
        .love = percent(state->love),
    };
    *out = snapshot;
    return true;
}
