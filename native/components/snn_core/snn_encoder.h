/*
 * Original companion/encoder.py population / event encoder for 107 inputs.
 * No platform dependencies. The caller supplies *already sampled* senses
 * once per second and an 8-bit RNG callback for each active input at 50ms.
 *
 * Group offsets, tent functions and the three-tick event bursts match the
 * source Python Codificador; this is not yet a full real-sensor adapter.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_kernel.h"

enum {
    MEDVE_SNN_GROUPS = 20,
    MEDVE_SNN_DRIVES = 7,
    MEDVE_SNN_EVENT_NONE = -1,
    MEDVE_SNN_WEATHER_NONE = -1,
};

/* -1 denotes a missing event or weather reading. Other integer sensors
 * use the same units as companion/encoder.py::Codificador.codificar. */
typedef struct {
    int32_t minute;           /* minute of day, 0..1440 */
    bool weekend;
    int32_t touch_region;     /* -1 / 0..3 */
    int32_t touch_type;       /* -1 / 0..3 */
    int32_t touches_60s;
    int32_t seconds_no_touch;
    int32_t movement;         /* -1 / 0..3 */
    int32_t orientation;
    int32_t sound_level;
    int32_t sound_event;      /* -1 / 0..2 */
    bool night;
    int32_t battery;          /* normalized percent */
    bool charging;
    int32_t other;
    uint32_t other_state;     /* low six bits are six event signals */
    int32_t novelty;
    int32_t drives[MEDVE_SNN_DRIVES]; /* 0..100, mood pre-normalized */
    int32_t last_action;
    int32_t response;         /* -1 / 0..2 */
    int32_t weather;          /* -1 / 0..3 */
    bool has_temperature;
    int32_t temperature_c;    /* truncated int, matching int(g) in Python */
} medve_snn_senses_t;

typedef struct {
    uint16_t activation[MEDVE_SNN_N_IN];
    uint8_t burst[MEDVE_SNN_N_IN];
    uint16_t max_probability[MEDVE_SNN_N_IN];
} medve_snn_encoder_t;

typedef uint8_t (*medve_snn_draw8_fn)(void *context);

void medve_snn_encoder_init(medve_snn_encoder_t *encoder);

/* All validation occurs before state mutation, including event indices.
 * An invalid input leaves all activation and pending bursts intact. */
bool medve_snn_encoder_encode(medve_snn_encoder_t *encoder,
                              const medve_snn_senses_t *senses);

/* Caller-supplied callback must return an unbiased 8-bit random draw
 * (same contract as Python random.getrandbits(8)). Invoked ONLY when
 * activation[i] is nonzero and no event burst is pending at input i.
 * out_capacity must be >= 107; failure leaves the encoder unchanged. */
bool medve_snn_encoder_spikes(medve_snn_encoder_t *encoder,
                              uint16_t *out, size_t out_capacity,
                              medve_snn_draw8_fn draw8, void *context,
                              size_t *spike_count);

/* Companion on ES3C28P without calibrated sensors. Remove both population
 * activity and pending bursts rather than feed fabricated zero readings. */
void medve_snn_encoder_mask_minimal_game(medve_snn_encoder_t *encoder,bool clock_known);
