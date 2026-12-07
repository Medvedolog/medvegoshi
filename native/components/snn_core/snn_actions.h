/* Native C port of companion/actions.py::Acoes.
 * The 100 action descriptions and every DNF precondition are compiled
 * from the original Python catalogue ON THE BUILD HOST. No MicroPython
 * interpreter or parser runs on the ESP32-S3.
 *
 * This is a portable, allocation-free candidate/action policy. It does
 * not execute external actions or initiate sound, sensor or Flash I/O.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    MEDVE_SNN_ACTIONS = 100,
    MEDVE_SNN_ACTION_QUIET = 0,
    MEDVE_SNN_MIN_SPIKES = 4,
};

typedef struct {
    const char *name;
    uint8_t category;
    uint8_t sound;
    uint8_t energy_cost;
    int32_t duration_seconds; /* -1 means locked until condition */
    int32_t cooldown_seconds;
} medve_snn_action_info_t;

/* The field indices are generated from source, not manually assigned.
 * Context values not explicitly set are zero (Python ctx.get(key, 0)).
 * The ENERGY field is special only for action filtering: when absent,
 * Python Acoes.disponiveis uses its default value of 100.
 */
typedef struct {
    int32_t values[64];
    uint8_t present[64];
} medve_snn_action_context_t;

typedef struct {
    int64_t last_started[MEDVE_SNN_ACTIONS];
    int64_t lock_end; /* -1: indefinite; else Python Acoes.fim */
    uint16_t current;
} medve_snn_action_state_t;

size_t medve_snn_action_count(void);
const char *medve_snn_action_field_name(size_t index);
size_t medve_snn_action_field_count(void);
bool medve_snn_action_info(size_t action, medve_snn_action_info_t *out);
void medve_snn_action_context_clear(medve_snn_action_context_t *ctx);
bool medve_snn_action_context_set(medve_snn_action_context_t *ctx,
                                   const char *name, int32_t value);
bool medve_snn_action_possible(size_t action,
                                const medve_snn_action_context_t *ctx);
void medve_snn_action_state_init(medve_snn_action_state_t *state);
bool medve_snn_actions_available(const medve_snn_action_state_t *state,
                                  const medve_snn_action_context_t *ctx,
                                  int64_t now_seconds,
                                  uint8_t mask[MEDVE_SNN_ACTIONS]);
size_t medve_snn_actions_choose(
    const uint16_t counts[MEDVE_SNN_ACTIONS],
    const uint8_t mask[MEDVE_SNN_ACTIONS],
    const int32_t potential[MEDVE_SNN_ACTIONS]);
bool medve_snn_actions_locked(const medve_snn_action_state_t *state,
                               int64_t now_seconds);
bool medve_snn_actions_execute(medve_snn_action_state_t *state,
                                size_t action, int64_t now_seconds,
                                uint8_t *energy_cost);
void medve_snn_actions_unlock(medve_snn_action_state_t *state);
