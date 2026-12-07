/* Original Acoes policy from companion/actions.py.
 *
 * Generated action descriptions, DNF clauses and terms are defined
 * by native/tools/gen_snn_actions_catalog.py. The C policy has no
 * dynamic allocation or string parsing during filtering.
 */
#include "snn_actions.h"
#include <limits.h>
#include <string.h>

typedef struct {
    uint8_t field;
    char comparator;  /* '<', '>', or zero for truthy */
    int16_t threshold;
} medve_snn_action_term_t;

typedef struct {
    uint16_t start;
    uint8_t count;
} medve_snn_action_clause_t;

typedef struct {
    const char *name;
    uint8_t category;
    uint8_t sound;
    uint8_t cost;
    int32_t duration;
    int32_t cooldown;
    uint16_t clause_start;
    uint8_t clause_count;
} medve_snn_action_desc_t;

#include "snn_actions_catalog.inc"

_Static_assert(sizeof(action_catalog)/sizeof(action_catalog[0]) ==
               MEDVE_SNN_ACTIONS, "original 100-action catalogue changed");
_Static_assert(sizeof(action_fields)/sizeof(action_fields[0]) <= 64,
               "action context field array too small");

size_t medve_snn_action_count(void) { return MEDVE_SNN_ACTIONS; }
size_t medve_snn_action_field_count(void)
{
    return sizeof(action_fields) / sizeof(action_fields[0]);
}
const char *medve_snn_action_field_name(size_t index)
{
    return index < medve_snn_action_field_count() ?
           action_fields[index] : NULL;
}
bool medve_snn_action_info(size_t action, medve_snn_action_info_t *out)
{
    if (!out || action >= MEDVE_SNN_ACTIONS) return false;
    const medve_snn_action_desc_t *a = &action_catalog[action];
    medve_snn_action_info_t info = {
        a->name, a->category, a->sound, a->cost,
        a->duration, a->cooldown
    };
    *out = info;
    return true;
}
void medve_snn_action_context_clear(medve_snn_action_context_t *ctx)
{
    if (ctx) memset(ctx, 0, sizeof(*ctx));
}
bool medve_snn_action_context_set(medve_snn_action_context_t *ctx,
                                   const char *name, int32_t value)
{
    if (!ctx || !name) return false;
    for (size_t i = 0; i < medve_snn_action_field_count(); ++i) {
        if (strcmp(name, action_fields[i]) == 0) {
            ctx->values[i] = value;
            ctx->present[i] = 1;
            return true;
        }
    }
    return false;
}
bool medve_snn_action_possible(size_t action,
                                const medve_snn_action_context_t *ctx)
{
    if (!ctx || action >= MEDVE_SNN_ACTIONS) return false;
    const medve_snn_action_desc_t *a = &action_catalog[action];
    if (!a->clause_count) return true;
    for (size_t c = a->clause_start;
         c < (size_t)a->clause_start + a->clause_count; ++c) {
        const medve_snn_action_clause_t *clause = &action_clauses[c];
        bool ok = true;
        for (size_t t = clause->start;
             t < (size_t)clause->start + clause->count; ++t) {
            const medve_snn_action_term_t *term = &action_terms[t];
            const int32_t value = ctx->present[term->field] ?
                                  ctx->values[term->field] : 0;
            if ((term->comparator == '<' && !(value < term->threshold)) ||
                (term->comparator == '>' && !(value > term->threshold)) ||
                (term->comparator == 0 && value == 0)) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}
void medve_snn_action_state_init(medve_snn_action_state_t *state)
{
    if (!state) return;
    for (size_t i = 0; i < MEDVE_SNN_ACTIONS; ++i)
        state->last_started[i] = INT64_C(-1000000000);
    state->current = MEDVE_SNN_ACTION_QUIET;
    state->lock_end = 0;
}
bool medve_snn_actions_available(const medve_snn_action_state_t *state,
                                  const medve_snn_action_context_t *ctx,
                                  int64_t now_seconds,
                                  uint8_t mask[MEDVE_SNN_ACTIONS])
{
    if (!state || !ctx || !mask) return false;
    int32_t energy = 100; /* exact source default ctx.get('energia',100) */
    for (size_t k = 0; k < medve_snn_action_field_count(); ++k) {
        if (strcmp(action_fields[k], "energia") == 0 && ctx->present[k]) {
            energy = ctx->values[k];
            break;
        }
    }
    for (size_t i = 0; i < MEDVE_SNN_ACTIONS; ++i) {
        const medve_snn_action_desc_t *a = &action_catalog[i];
        const bool ok =
            now_seconds - state->last_started[i] >= a->cooldown &&
            medve_snn_action_possible(i, ctx) &&
            !(a->cost >= 3 && (int64_t)energy * 10 < 400);
        mask[i] = ok ? 1 : 0;
    }
    /* Quiet is always available, even during its own cooldown. */
    mask[MEDVE_SNN_ACTION_QUIET] = 1;
    return true;
}
size_t medve_snn_actions_choose(
    const uint16_t counts[MEDVE_SNN_ACTIONS],
    const uint8_t mask[MEDVE_SNN_ACTIONS],
    const int32_t potential[MEDVE_SNN_ACTIONS])
{
    if (!counts || !mask || !potential) return MEDVE_SNN_ACTION_QUIET;
    size_t best = MEDVE_SNN_ACTION_QUIET;
    uint16_t best_count = 0;
    int32_t best_voltage = INT32_C(-1000000000);
    for (size_t i = 0; i < MEDVE_SNN_ACTIONS; ++i) {
        if (!mask[i]) continue;
        if (counts[i] > best_count ||
            (counts[i] == best_count && potential[i] > best_voltage)) {
            best = i;
            best_count = counts[i];
            best_voltage = potential[i];
        }
    }
    return best_count >= MEDVE_SNN_MIN_SPIKES ?
           best : MEDVE_SNN_ACTION_QUIET;
}
bool medve_snn_actions_locked(const medve_snn_action_state_t *state,
                               int64_t now_seconds)
{
    return state && (state->lock_end == -1 ||
                     now_seconds < state->lock_end);
}
bool medve_snn_actions_execute(medve_snn_action_state_t *state,
                                size_t action, int64_t now_seconds,
                                uint8_t *energy_cost)
{
    if (!state || !energy_cost || action >= MEDVE_SNN_ACTIONS ||
        now_seconds < 0) return false;
    const medve_snn_action_desc_t *a = &action_catalog[action];
    if (a->duration > 0 && now_seconds > INT64_MAX - a->duration)
        return false;
    state->current = (uint16_t)action;
    state->last_started[action] = now_seconds;
    state->lock_end = a->duration < 0 ? -1 :
                      now_seconds + a->duration;
    *energy_cost = a->cost;
    return true;
}
void medve_snn_actions_unlock(medve_snn_action_state_t *state)
{
    if (state) state->lock_end = 0;
}
