/* Original companion/reward.py::Recompensa, portable C11.
 * Reward attribution is kept separate from the SNN learning weight update.
 * Events are explicit, not trusted arbitrary strings from the UI.
 * Calling this module does NOT execute sounds, animations or Flash writes.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_actions.h"

enum { MEDVE_REWARD_DRIVES = 7, MEDVE_REWARD_MAX_EVENTS = 2 };
typedef enum {
    MEDVE_EVENT_ESTRELA, MEDVE_EVENT_CARINHO, MEDVE_EVENT_JOGO_FIM,
    MEDVE_EVENT_JOGO_REPETIU, MEDVE_EVENT_SOCIAL_OK,
    MEDVE_EVENT_SHH, MEDVE_EVENT_SACUDIDA_LEVE,
    MEDVE_EVENT_SACUDIDA_FORTE, MEDVE_EVENT_DESLIGOU,
    MEDVE_EVENT_COMIDA, MEDVE_EVENT_TOQUE, MEDVE_EVENT_BARULHO,
    MEDVE_EVENT_NOVIDADE, MEDVE_EVENT_OTHER,
    MEDVE_EVENT_COUNT
} medve_reward_event_t;
typedef struct {
    int32_t value;
    uint16_t action;
    const char *reason; /* original event name or expiration reason */
} medve_reward_item_t;
typedef struct {
    size_t count;
    medve_reward_item_t items[MEDVE_REWARD_MAX_EVENTS];
} medve_reward_result_t;
typedef struct {
    bool active;
    uint16_t action;
    int64_t deadline_ms;
} medve_reward_wait_sound_t;
typedef struct {
    bool active;
    uint16_t action;
    int64_t deadline_ms, started_ms;
    uint16_t habituation_at_start;
} medve_reward_wait_touch_t;
typedef struct {
    uint16_t recent[MEDVE_SNN_ACTIONS]; /* Python array('H') */
    uint16_t current_action;
    int64_t started_ms;
    uint16_t current_habituation;
    medve_reward_wait_sound_t waiting_sound;
    medve_reward_wait_touch_t waiting_touch;
    int32_t last_reward;
    const char *last_reason;
} medve_snn_reward_t;

const char *medve_snn_reward_event_name(medve_reward_event_t event);
void medve_snn_reward_init(medve_snn_reward_t *r);
bool medve_snn_reward_habituation(medve_snn_reward_t *r);
/* Source's action_started arms pending unanswered interactions and
 * returns intrinsic sound cost (zero for silent action). */
bool medve_snn_reward_started(medve_snn_reward_t *r, size_t action,
                              int64_t timestamp_ms, bool quiet_hours,
                              int32_t *intrinsic_reward);
/* drives[i] must be the normalized value returned by
 * companion.drives.Drives.get(i), not the raw x10 drives state. */
bool medve_snn_reward_event(medve_snn_reward_t *r,
                            medve_reward_event_t event, int64_t timestamp_ms,
                            const int32_t drives[MEDVE_REWARD_DRIVES],
                            medve_reward_result_t *out);
/* Expiry checker called once per second; can emit both penalties. */
bool medve_snn_reward_tick(medve_snn_reward_t *r, int64_t timestamp_ms,
                           medve_reward_result_t *out);
