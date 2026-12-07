/* Deterministic FT6336-to-Companion sensor bridge for LAB SHADOW mode.
 *
 * Only actual LVGL touch contacts are measured; there is NO fake IMU,
 * microphone, battery monitor, RTC, weather or Wi-Fi sensor.
 * The lab clock is explicitly uptime, and battery=100 is a documented
 * benign surrogate (NOT a real battery reading). This must NOT be
 * enabled as the production autonomous sensor adapter.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_cerebro.h"

enum { MEDVE_SNN_LAB_TOUCH_HISTORY = 32 };
typedef struct {
    int64_t taps[MEDVE_SNN_LAB_TOUCH_HISTORY];
    int64_t press_started_ms;
    int64_t last_touch_ms;
    uint8_t count,write_at;
    bool pressed,has_press;
    int32_t pending_region,pending_type;
    int32_t pressed_region;
} medve_snn_lab_sensor_t;

void medve_snn_lab_sensor_init(medve_snn_lab_sensor_t *state);
void medve_snn_lab_sensor_touch(medve_snn_lab_sensor_t *state,
                                bool pressed,int32_t x,int32_t y,
                                int64_t monotonic_ms);
bool medve_snn_lab_sensor_sample(medve_snn_lab_sensor_t *state,
                                 int64_t monotonic_ms,
                                 medve_snn_sample_t *sample);
