/* Faithful C11 port of companion/encoder.py::Codificador.
 *
 * Original group offsets and tent population curves are kept intact.
 * Encoding is called once per simulated second, while spikes() is
 * called every 50ms. Event bursts last exactly three network ticks.
 * No heap, platform I/O, LVGL, ESP-IDF or neural state persistence.
 */
#include "snn_encoder.h"
#include <limits.h>
#include <string.h>

enum {
    BASE_HOUR = 0,          /* 8 */
    BASE_DAY = 8,           /* 2 */
    BASE_TOUCH_REGION = 10,/* 4 */
    BASE_TOUCH_TYPE = 14,  /* 4 */
    BASE_TOUCH_FREQ = 18,  /* 4 */
    BASE_NO_TOUCH = 22,    /* 6 */
    BASE_MOVEMENT = 28,    /* 4 */
    BASE_ORIENTATION = 32, /* 3 */
    BASE_SOUND_LEVEL = 35, /* 4 */
    BASE_SOUND_EVENT = 39, /* 3 */
    BASE_LIGHT = 42,       /* 2 */
    BASE_BATTERY = 44,     /* 5 */
    BASE_OTHER = 49,       /* 3 */
    BASE_OTHER_STATE = 52, /* 6 */
    BASE_NOVELTY = 58,     /* 3 */
    BASE_DRIVES = 61,      /* 28 */
    BASE_LAST = 89,        /* 8 */
    BASE_RESPONSE = 97,    /* 3 */
    BASE_WEATHER = 100,    /* 4 */
    BASE_TEMP = 104,       /* 3 */
    END_INPUTS = 107,
    BURST_TICKS = 3,
    PROBABILITY_MAX = 128,
};
_Static_assert((int)END_INPUTS == (int)MEDVE_SNN_N_IN,
               "Companion original group layout has changed");

static int32_t smaller(int32_t left, int32_t right)
{
    return left < right ? left : right;
}

static int32_t larger(int32_t left, int32_t right)
{
    return left > right ? left : right;
}

static void population(medve_snn_encoder_t *e, size_t base,
                       int count, int32_t value,
                       int32_t low, int32_t high, bool circular)
{
    const int32_t range = high - low;
    const int32_t step = range / (circular ? count : count - 1);
    for (int k = 0; k < count; ++k) {
        const int32_t center = low + k * step;
        int64_t distance = (int64_t)value - center;
        if (distance < 0) distance = -distance;
        if (circular && distance > range / 2)
            distance = range - distance;
        const int64_t score =
            distance < step ? (255 * (step - distance)) / step : 0;
        e->activation[base + (size_t)k] = (uint16_t)score;
    }
}

static void binary(medve_snn_encoder_t *e, size_t base,
                   int index, bool enabled)
{
    e->activation[base + (size_t)index] = enabled ? 255 : 0;
}

static void event(medve_snn_encoder_t *e, size_t base, int index)
{
    if (index >= 0)
        e->burst[base + (size_t)index] = BURST_TICKS;
}

static int base2log(int32_t value)
{
    int log = 0;
    uint64_t n = (uint64_t)value + 1u;
    while (n > 1u) {
        n >>= 1;
        ++log;
    }
    return log;
}

static bool valid_event(int32_t value, int32_t limit)
{
    return value >= -1 && value < limit;
}

void medve_snn_encoder_init(medve_snn_encoder_t *e)
{
    if (!e) return;
    memset(e, 0, sizeof(*e));
    for (size_t i = 0; i < MEDVE_SNN_N_IN; ++i)
        e->max_probability[i] = PROBABILITY_MAX;
}

bool medve_snn_encoder_encode(medve_snn_encoder_t *e,
                              const medve_snn_senses_t *s)
{
    if (!e || !s || s->minute < 0 || s->minute > 1440 ||
        s->touches_60s < 0 || s->seconds_no_touch < 0 ||
        !valid_event(s->touch_region, 4) ||
        !valid_event(s->touch_type, 4) ||
        !valid_event(s->movement, 4) ||
        !valid_event(s->sound_event, 3) ||
        !valid_event(s->response, 3) ||
        !valid_event(s->weather, 4))
        return false;

    /* Only valid group indices are allowed to enqueue spikes. A future
       input adapter may clamp other analog sensors before this call. */
    population(e, BASE_HOUR, 8, s->minute, 0, 1440, true);
    binary(e, BASE_DAY, 0, !s->weekend);
    binary(e, BASE_DAY, 1, s->weekend);
    event(e, BASE_TOUCH_REGION, s->touch_region);
    event(e, BASE_TOUCH_TYPE, s->touch_type);
    population(e, BASE_TOUCH_FREQ, 4, smaller(s->touches_60s, 20), 0, 21, false);
    population(e, BASE_NO_TOUCH, 6, smaller(base2log(s->seconds_no_touch), 14),
               0, 15, false);
    event(e, BASE_MOVEMENT, s->movement);
    population(e, BASE_ORIENTATION, 3, s->orientation, 0, 3, false);
    population(e, BASE_SOUND_LEVEL, 4, s->sound_level, 0, 101, false);
    event(e, BASE_SOUND_EVENT, s->sound_event);
    binary(e, BASE_LIGHT, 0, !s->night);
    binary(e, BASE_LIGHT, 1, s->night);
    for (int k = 0; k < 4; ++k) {
        const int64_t distance =
            (int64_t)s->battery - (int64_t)k * 33;
        const int64_t absolute = distance < 0 ? -distance : distance;
        e->activation[BASE_BATTERY + (size_t)k] =
            absolute < 33 ? (uint16_t)((255 * (33 - absolute)) / 33) : 0;
    }
    binary(e, BASE_BATTERY, 4, s->charging);
    population(e, BASE_OTHER, 3, s->other, 0, 3, false);
    for (int k = 0; k < 6; ++k)
        if ((s->other_state >> k) & 1u)
            event(e, BASE_OTHER_STATE, k);
    population(e, BASE_NOVELTY, 3, s->novelty, 0, 101, false);
    for (int i = 0; i < MEDVE_SNN_DRIVES; ++i) {
        const size_t base = BASE_DRIVES + 4u * (size_t)i;
        for (int k = 0; k < 4; ++k) {
            const int64_t distance =
                (int64_t)s->drives[i] - (int64_t)k * 33;
            const int64_t absolute = distance < 0 ? -distance : distance;
            e->activation[base + (size_t)k] =
                absolute < 33 ? (uint16_t)((255 * (33 - absolute)) / 33) : 0;
        }
    }
    const uint32_t hashed = (uint32_t)s->last_action * 37u;
    for (int k = 0; k < 8; ++k)
        binary(e, BASE_LAST, k, ((hashed >> k) & 1u) != 0u);
    event(e, BASE_RESPONSE, s->response);
    for (int k = 0; k < 4; ++k)
        binary(e, BASE_WEATHER, k, s->weather == k);
    for (int k = 0; k < 3; ++k)
        binary(e, BASE_TEMP, k, false);
    if (s->has_temperature)
        population(e, BASE_TEMP, 3,
                   larger(5, smaller(35, s->temperature_c)),
                   5, 36, false);
    return true;
}

bool medve_snn_encoder_spikes(medve_snn_encoder_t *e,
                              uint16_t *out, size_t capacity,
                              medve_snn_draw8_fn draw8, void *context,
                              size_t *spike_count)
{
    if (!e || !out || capacity < MEDVE_SNN_N_IN ||
        !draw8 || !spike_count) return false;
    size_t n = 0;
    for (size_t i = 0; i < MEDVE_SNN_N_IN; ++i) {
        if (e->burst[i]) {
            --e->burst[i];
            out[n++] = (uint16_t)i;
        } else if (e->activation[i]) {
            const uint8_t random8 = draw8(context);
            const uint32_t threshold =
                ((uint32_t)e->activation[i] * e->max_probability[i]) >> 8;
            if (random8 < threshold)
                out[n++] = (uint16_t)i;
        }
    }
    *spike_count = n;
    return true;
}

static void clear_inputs(medve_snn_encoder_t *e,size_t start,size_t end)
{
    memset(e->activation+start,0,(end-start)*sizeof(e->activation[0]));
    memset(e->burst+start,0,(end-start)*sizeof(e->burst[0]));
}
void medve_snn_encoder_mask_minimal_game(medve_snn_encoder_t *e,bool clock_known)
{
    if (!e) return;
    if (!clock_known) clear_inputs(e,BASE_HOUR,BASE_TOUCH_REGION);
    clear_inputs(e,BASE_MOVEMENT,BASE_LIGHT);
    /* Ambient light, battery, proximity and novelty are not measured. */
    clear_inputs(e,BASE_LIGHT,BASE_DRIVES);
    clear_inputs(e,BASE_WEATHER,END_INPUTS);
}
