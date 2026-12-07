/* N4F4: physical-mic consent generations, portable C11.
 * Access the whole struct under the platform's mic_lock. Repeated
 * requests for an already active state are idempotent; a rapid
 * stop/start changes the epoch even if the audio task never ran
 * between them, forcing an RX restart and stale DMA discard.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t generation;
    bool requested;
} medve_mic_consent_t;

static inline bool medve_mic_consent_set(medve_mic_consent_t *state,
                                         bool requested)
{
    if(!state)return false;
    if(state->requested==requested)return false;
    state->requested=requested;
    state->generation++;
    return true;
}
static inline bool medve_mic_consent_requires_rearm(
    const medve_mic_consent_t *state,uint32_t observed_generation)
{
    return state && state->generation!=observed_generation;
}
