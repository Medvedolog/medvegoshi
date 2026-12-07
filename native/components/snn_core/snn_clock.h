/* Companion/relogio.py time-habit learning, in portable C11.
 * 72 learned 20-minute cells per output; caller-owned int16 weights.
 * No RTC, timer, Python interpreter, heap or storage operations.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { MEDVE_SNN_CLOCK_BINS = 72, MEDVE_SNN_CLOCK_STEP = 20,
       MEDVE_SNN_CLOCK_LIMIT = 1500 };
typedef struct {
    size_t outputs;             /* original brain has 100 */
    int16_t *weights;          /* [72 * outputs], caller-owned */
} medve_snn_clock_t;
bool medve_snn_clock_init(medve_snn_clock_t *clock, size_t outputs,
                          int16_t *weights);
bool medve_snn_clock_cells(int64_t minute, size_t *base,
                           size_t *next, int32_t *fraction);
/* Add learned currents to an array('h') compatible buffer.
 * Reject overflowing source-range direct currents before any mutation. */
bool medve_snn_clock_current(const medve_snn_clock_t *clock,
                             int64_t minute, int16_t *direct);
/* Original Relogio.recompensa: separately credits the minute
 * at which action STARTED, including delayed negative rewards. */
bool medve_snn_clock_reward(medve_snn_clock_t *clock, int32_t reward,
                            size_t action, int64_t action_start_minute,
                            int32_t eta);
bool medve_snn_clock_forget(medve_snn_clock_t *clock);
