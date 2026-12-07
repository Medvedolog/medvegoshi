/* N4: experimental render-only SNN cue gate, independent of user saves.
 * This is touch-triggered LAB auto-mimicry, NOT production autonomy.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_action_route.h"

typedef struct {
    int64_t activated_ms;
    int64_t last_event_ms;
    int64_t last_decision_ms;
    int64_t last_display_ms;
    bool has_shown;
} medve_snn_auto_gate_t;

void medve_snn_auto_gate_start(medve_snn_auto_gate_t *gate,int64_t now_ms);

/* The only effect is an eligible SHORT SILENT visual cue.
 * Requires explicitly selected auto mode, a real owner event since
 * selection, a decision following it, and time/frequency limits.
 * On refusal neither *gate nor *out are changed.
 */
bool medve_snn_auto_prepare(medve_snn_auto_gate_t *gate,size_t action,
                             int64_t decision_ms,int64_t owner_event_ms,
                             int64_t now_ms,bool lab_active,
                             bool auto_enabled,medve_snn_route_t *out);
