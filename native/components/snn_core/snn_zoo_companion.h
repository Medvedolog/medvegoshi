/* Host-testable game adapter for the first native Zoo "Сам" screen. */
#pragma once
#include "snn_owner.h"

typedef enum {
    MEDVE_COMP_NONE, MEDVE_COMP_LOOK, MEDVE_COMP_WALK, MEDVE_COMP_HAPPY,
    MEDVE_COMP_SAD, MEDVE_COMP_SLEEP, MEDVE_COMP_WAKE, MEDVE_COMP_EAT,
    MEDVE_COMP_JUMP, MEDVE_COMP_DANCE, MEDVE_COMP_SPIN, MEDVE_COMP_PARTY,
    MEDVE_COMP_TREMBLE, MEDVE_COMP_LAUGH, MEDVE_COMP_SCAN, MEDVE_COMP_STARTLE,
    MEDVE_COMP_APPROACH
} medve_companion_motion_t;

typedef struct {
    medve_snn_cerebro_t *brain;
    int64_t last_second, last_touch, food_until, last_event;
    int64_t touches[32];
    unsigned touch_count, touch_next;
    int32_t touch_region, touch_type;
    uint8_t allowed[MEDVE_SNN_ACTIONS];
} medve_companion_t;

typedef struct {
    uint16_t action;
    medve_companion_motion_t motion;
    const char *speech;
    bool started;
    const char *label_ru; /* immutable Russian name for diagnostics */
} medve_companion_cue_t;

bool medve_companion_init(medve_companion_t *state,medve_snn_cerebro_t *brain,
                          int64_t now);
bool medve_companion_carry(medve_companion_t *s,int64_t now);
bool medve_companion_event(medve_companion_t *state,medve_reward_event_t event,
                           int64_t now);
/* Unknown local time is -1. Explicit night only sets the manual night mode;
 * without a genuine minute no clock channels or time-habit learning run. */
bool medve_companion_step(medve_companion_t *state,int64_t now,
                          int32_t local_minute,bool weekend,bool night,
                          const medve_snn_random_t *rng,medve_companion_cue_t *cue);
