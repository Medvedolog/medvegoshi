/* N4F1: prevent neural visual output crossing Pip/Ryska sessions.
 * UI-owned metadata only, NOT an isolated learned brain per animal.
 * Portable C11; no LVGL, FreeRTOS, filesystem, hardware or allocations.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MEDVE_SNN_PET_NONE=0,
    MEDVE_SNN_PET_PIP=1,
    MEDVE_SNN_PET_RYSKA=2
} medve_snn_pet_source_t;

typedef struct {
    medve_snn_pet_source_t most_recent_pet;
    int64_t most_recent_ms;
} medve_snn_pet_scope_t;

static inline void medve_snn_pet_scope_reset(medve_snn_pet_scope_t *scope)
{
    if(!scope)return;
    scope->most_recent_pet=MEDVE_SNN_PET_NONE;
    scope->most_recent_ms=-1;
}

/* Return false and do not mutate state on invalid/nonchronological input. */
static inline bool medve_snn_pet_scope_record(medve_snn_pet_scope_t *scope,
                                               medve_snn_pet_source_t pet,
                                               int64_t ms)
{
    if(!scope||ms<0||ms<scope->most_recent_ms||
       (pet!=MEDVE_SNN_PET_PIP&&pet!=MEDVE_SNN_PET_RYSKA))
        return false;
    scope->most_recent_pet=pet;
    scope->most_recent_ms=ms;
    return true;
}

/* Only the most recently interacting pet is eligible. A former
 * animal's timestamp cannot authorize an animation on another page. */
static inline int64_t medve_snn_pet_scope_event_for(
    const medve_snn_pet_scope_t *scope,medve_snn_pet_source_t pet)
{
    return scope&&scope->most_recent_pet==pet&&
           (pet==MEDVE_SNN_PET_PIP||pet==MEDVE_SNN_PET_RYSKA)
           ? scope->most_recent_ms:-1;
}
