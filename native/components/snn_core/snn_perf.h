/* Allocation-free rolling SNN 1-second compute-time measurements.
 * These are ONE-WORKER duty estimates, not global CPU utilization.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { MEDVE_SNN_PERF_WINDOW = 32, MEDVE_SNN_BUDGET_US = 750000 };
typedef struct {
    uint32_t samples[MEDVE_SNN_PERF_WINDOW];
    uint32_t observed;
    uint32_t missed_budget;
    uint8_t used;
    uint8_t next;
    uint32_t last_us;
} medve_snn_perf_t;
typedef struct {
    uint32_t count, missed_budget;
    uint32_t last_us, mean_us, p95_us, worst_us;
} medve_snn_perf_stats_t;
void medve_snn_perf_init(medve_snn_perf_t *state);
bool medve_snn_perf_add(medve_snn_perf_t *state,uint32_t duration_us);
bool medve_snn_perf_read(const medve_snn_perf_t *state,
                         medve_snn_perf_stats_t *out);
