/* Direct source-compatible port: companion/relogio.py::Relogio.
 * Explicit Python floor division is essential for negative currents
 * and penalties. No fixed wall clock is assumed by this module.
 */
#include "snn_clock.h"
#include <limits.h>
#include <stdint.h>

enum { K_POS = 24, K_NEG = 8, FORGET_PCT = 1 };
static int64_t floor_div(int64_t numerator, int64_t denominator)
{
    const int64_t q = numerator / denominator;
    const int64_t r = numerator % denominator;
    return q - (r != 0 && ((numerator < 0) != (denominator < 0)));
}
static bool valid(const medve_snn_clock_t *clock)
{
    return clock && clock->weights && clock->outputs > 0 &&
           clock->outputs <= 100;
}
bool medve_snn_clock_init(medve_snn_clock_t *clock, size_t outputs,
                          int16_t *weights)
{
    if (!clock || !weights || !outputs || outputs > 100) return false;
    clock->outputs = outputs;
    clock->weights = weights;
    return true;
}
bool medve_snn_clock_cells(int64_t minute, size_t *base,
                           size_t *next, int32_t *fraction)
{
    if (!base || !next || !fraction) return false;
    int64_t normalized = minute % 1440;
    if (normalized < 0) normalized += 1440;
    const size_t b = (size_t)(normalized / MEDVE_SNN_CLOCK_STEP);
    *base = b;
    *next = (b + 1) % MEDVE_SNN_CLOCK_BINS;
    *fraction = (int32_t)(normalized % MEDVE_SNN_CLOCK_STEP);
    return true;
}
bool medve_snn_clock_current(const medve_snn_clock_t *clock,
                             int64_t minute, int16_t *direct)
{
    if (!valid(clock) || !direct) return false;
    size_t b, b1;
    int32_t frac;
    medve_snn_clock_cells(minute, &b, &b1, &frac);
    const size_t n = clock->outputs;
    /* Two-phase update: never partially modify the caller's current. */
    for (size_t o = 0; o < n; ++o) {
        const int64_t value =
            (int64_t)clock->weights[b*n+o] * (MEDVE_SNN_CLOCK_STEP-frac) +
            (int64_t)clock->weights[b1*n+o] * frac;
        const int64_t sum = (int64_t)direct[o] +
                            floor_div(value, MEDVE_SNN_CLOCK_STEP);
        if (sum < INT16_MIN || sum > INT16_MAX) return false;
    }
    for (size_t o = 0; o < n; ++o) {
        const int64_t value =
            (int64_t)clock->weights[b*n+o] * (MEDVE_SNN_CLOCK_STEP-frac) +
            (int64_t)clock->weights[b1*n+o] * frac;
        direct[o] = (int16_t)(direct[o] +
                     floor_div(value, MEDVE_SNN_CLOCK_STEP));
    }
    return true;
}
bool medve_snn_clock_reward(medve_snn_clock_t *clock, int32_t reward,
                            size_t action, int64_t minute, int32_t eta)
{
    if (!valid(clock) || action >= clock->outputs || eta < 0 ||
        eta > 100 || reward < -10000 || reward > 10000) return false;
    size_t b, b1;
    int32_t frac;
    medve_snn_clock_cells(minute, &b, &b1, &frac);
    const int64_t d = (int64_t)eta * reward *
                      (reward > 0 ? K_POS : K_NEG);
    const size_t indices[2] = {b*clock->outputs+action,
                                b1*clock->outputs+action};
    const int32_t fractions[2] = {MEDVE_SNN_CLOCK_STEP-frac,frac};
    /* Deliberately sequential, as in Python: the two cells can be equal
       only with a different source configuration (not this 72-cell map). */
    for (int k = 0; k < 2; ++k) {
        const size_t index = indices[k];
        int64_t updated = (int64_t)clock->weights[index] +
                          floor_div(d*fractions[k],MEDVE_SNN_CLOCK_STEP);
        if (updated > MEDVE_SNN_CLOCK_LIMIT) updated = MEDVE_SNN_CLOCK_LIMIT;
        if (updated < -MEDVE_SNN_CLOCK_LIMIT) updated = -MEDVE_SNN_CLOCK_LIMIT;
        clock->weights[index] = (int16_t)updated;
    }
    return true;
}
bool medve_snn_clock_forget(medve_snn_clock_t *clock)
{
    if (!valid(clock)) return false;
    const size_t count = MEDVE_SNN_CLOCK_BINS * clock->outputs;
    for (size_t i = 0; i < count; ++i) {
        const int32_t weight = clock->weights[i];
        if (!weight) continue;
        const int32_t absolute = weight > 0 ? weight : -weight;
        const int32_t decay = (absolute * FORGET_PCT + 99) / 100;
        clock->weights[i] = (int16_t)(weight > 0 ?
                                    weight-decay : weight+decay);
    }
    return true;
}
