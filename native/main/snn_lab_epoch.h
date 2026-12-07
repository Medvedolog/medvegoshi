/* N3F4: source-shared, side-effect-free generation gates for LAB.
 *
 * The LVGL owner drains queues on pause/resume. These checks protect
 * against a worker publication racing with that drain. The already
 * executing Cerebro call is NOT rolled back and cannot control pets.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

static inline bool medve_snn_lab_command_current(uint32_t message_generation,
                                                   uint32_t current_generation,
                                                   bool active)
{
    return active && message_generation==current_generation;
}

static inline bool medve_snn_lab_result_visible(uint32_t result_generation,
                                                 uint32_t current_generation,
                                                 bool active,bool failed,bool ok)
{
    /* A current-generation failure report may be displayed after stop;
       normal decisions must be suppressed while paused or failed. */
    return result_generation==current_generation &&
           (active || (failed && !ok));
}
