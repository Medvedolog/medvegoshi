/* Portable adult Zoo care model from main.py, deliberately not Pip-KeyPet.
 *
 * The UI chooses life stage / effective sleep and owns privacy, speech,
 * sound, animation, time accumulation and save/load. Egg, star, ageing,
 * accelerated time, offline catch-up scheduling, and AI are not modeled.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    double satiety, happiness, energy, health; /* 0..100 */
    uint8_t waste;                            /* 0..3 */
    bool sick, asleep, nap;
} medve_zoo_care_t;

typedef enum {
    MEDVE_ZOO_CARE_FEED=0, MEDVE_ZOO_CARE_AFFECTION, MEDVE_ZOO_CARE_BATH,
    MEDVE_ZOO_CARE_MEDICINE, MEDVE_ZOO_CARE_BODY_TOUCH
} medve_zoo_care_action_t;

typedef enum {
    MEDVE_ZOO_CARE_INVALID=0, MEDVE_ZOO_CARE_APPLIED, MEDVE_ZOO_CARE_FULL,
    MEDVE_ZOO_CARE_NOT_SICK, MEDVE_ZOO_CARE_SLEEPING
} medve_zoo_care_result_t;

enum {
    MEDVE_ZOO_CARE_EVENT_SLEEP = 1u << 0,
    MEDVE_ZOO_CARE_EVENT_NAP   = 1u << 1,
    MEDVE_ZOO_CARE_EVENT_WAKE  = 1u << 2,
    MEDVE_ZOO_CARE_EVENT_SICK  = 1u << 3
};

typedef double (*medve_zoo_care_random_fn)(void *ctx); /* uniform [0,1) */

void medve_zoo_care_init(medve_zoo_care_t *state);
/* sleeping is the UI's effective sleep (after any awake grace). The four
 * menu actions honor it. BODY_TOUCH represents an already accepted body
 * release from the animated Python path (which gives +3 regardless of sleep).
 * The UI owns wake grace and body hit-testing. APPLIED is not a dirty bit:
 * a clamped stat can remain at 100 after an accepted action. */
medve_zoo_care_result_t medve_zoo_care_apply(medve_zoo_care_t *state,
                                           medve_zoo_care_action_t action,
                                           bool sleeping);
/* Advance one game minute using explicit night and state->asleep/nap.
 * No RTC, timer, sleep estimation, idle work, or implicit RNG. At most two
 * draws are consumed, only in the same branches as the original.
 * Optional events are online feedback bits (sleep/nap/wake precedes sick).
 * Invalid state or needed RNG leaves state and events unchanged; caller RNG
 * may have advanced. Use offline only for explicit offline replay. */
bool medve_zoo_care_tick_minute(medve_zoo_care_t *state, bool night,
                               bool offline, medve_zoo_care_random_fn random_unit,
                               void *random_ctx, unsigned *events);

