/* Portable original Zoo life-stage engine from main.py.
 * Not Pip, Ryska, care stats, renderer, clock driver or save storage.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    double age_minutes;
    unsigned adult_days; /* source egg initializes to a uniform 15..32 */
    bool departed;
} medve_zoo_life_t;

typedef enum {
    MEDVE_ZOO_LIFE_INVALID=0, MEDVE_ZOO_LIFE_EGG, MEDVE_ZOO_LIFE_JUVENILE,
    MEDVE_ZOO_LIFE_ADULT, MEDVE_ZOO_LIFE_ELDER, MEDVE_ZOO_LIFE_STAR
} medve_zoo_life_stage_t;

typedef enum {
    MEDVE_ZOO_CLOCK_UNKNOWN=0, MEDVE_ZOO_CLOCK_DAY, MEDVE_ZOO_CLOCK_NIGHT
} medve_zoo_life_clock_t;

typedef enum {
    MEDVE_ZOO_LIFE_EVENT_NONE=0, MEDVE_ZOO_LIFE_EVENT_HATCH,
    MEDVE_ZOO_LIFE_EVENT_GROW, MEDVE_ZOO_LIFE_EVENT_AGE,
    MEDVE_ZOO_LIFE_EVENT_DEPART, MEDVE_ZOO_LIFE_EVENT_REBIRTH_READY
} medve_zoo_life_event_t;

typedef struct {
    bool recovery_due;     /* original epoch guard accepted */
    unsigned care_minutes; /* caller replays at most 8 hours, never this engine */
} medve_zoo_life_offline_t;

enum {
    MEDVE_ZOO_LIFE_ADULT_DAYS_MIN=15, MEDVE_ZOO_LIFE_ADULT_DAYS_MAX=32,
    MEDVE_ZOO_LIFE_MAX_STEP_MS=60000, MEDVE_ZOO_LIFE_MAX_TIME_SCALE=144
};

/* No RNG here: caller supplies the source-bounded random adult lifetime. */
bool medve_zoo_life_init(medve_zoo_life_t *state, unsigned adult_days);
medve_zoo_life_stage_t medve_zoo_life_stage(const medve_zoo_life_t *state);
/* Optional synchronized or user-selected simulated local hour; unknown UTC
 * must not be passed as a local hour or silently mapped to midday. */
bool medve_zoo_life_clock_from_hour(double hour, medve_zoo_life_clock_t *clock);

/* Caller feeds bounded monotonic deltas, not wall-clock differences here.
 * Scale 1..144 models real time and the three original simulated speeds.
 * EGG always uses its original 10-minute hatch speed instead.
 * UNKNOWN never departs or requests rebirth. Departure occurs only if the
 * previous stage was ELDER, the new age reaches end, and clock is NIGHT.
 * No storage, care actions or speech; optional event output is transactional. */
bool medve_zoo_life_advance(medve_zoo_life_t *state, uint32_t elapsed_ms,
                            double time_scale, medve_zoo_life_clock_t clock,
                            medve_zoo_life_event_t *event);
/* A valid, already hit-tested egg tap adds 48 game minutes. Like Python the
 * state may cross the age threshold immediately, without an age-tick event. */
bool medve_zoo_life_warm_egg(medve_zoo_life_t *state);
/* Produces a separate candidate for commit-then-swap. Automatic rebirth is
 * allowed only for a star in confirmed daytime; manual re-egg needs explicit
 * confirmation. Candidate cannot alias current. A failed save means the
 * caller must keep both lifecycle and care state unchanged. */
bool medve_zoo_life_prepare_rebirth(const medve_zoo_life_t *current,
                                    medve_zoo_life_clock_t clock,
                                    bool explicit_reset_confirmed,
                                    unsigned adult_days,
                                    medve_zoo_life_t *candidate);
/* Exactly one boot recovery attempt per saved epoch, with independently
 * trusted Unix seconds. Unknown or invalid/reversed epochs do nothing.
 * Offline age may reach hatching but never marks departure. Caller owns
 * replaying care only in supported stages and any post-recovery sleep mode. */
bool medve_zoo_life_recover_offline(medve_zoo_life_t *state, uint64_t saved_epoch,
                                    uint64_t current_epoch, bool epochs_trusted,
                                    medve_zoo_life_offline_t *plan);

