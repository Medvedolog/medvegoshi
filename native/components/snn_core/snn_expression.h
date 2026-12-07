/* Original Companion action-to-expression lookup.
 * Compiled from companion/actions.py + companion/expressao.py on build host.
 * No dynamic source parser or Python runtime on ESP32.
 * A NULL movement/speech/sound means the source action has no such cue.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
    const char *name;
    const char *movement;
    const char *speech;
    const char *sound;
} medve_snn_expression_t;
bool medve_snn_expression_get(size_t action,medve_snn_expression_t *out);
