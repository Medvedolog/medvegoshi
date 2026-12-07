/* N3F2: opt-in bench-only Companion shadow brain.
 * LVGL is sole I2C/display/audio owner. No worker routine touches
 * LVGL, ES8311, pet_t, NVS or LittleFS. The worker only processes
 * queued copies of touch and sample inputs, and publishes decisions.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "snn_reward.h"
#include "snn_pet_scope.h"

typedef struct {
    uint16_t action;
    uint32_t neural_ticks;
    uint32_t elapsed_us;
    uint32_t mean_us;
    uint32_t p95_us;
    uint32_t worst_us;
    uint32_t completed;
    uint32_t missed_budget;
    uint32_t stack_free_bytes;
    size_t psram_bytes;
    size_t psram_free_bytes;
    size_t psram_largest_block;
    size_t internal_free_bytes;
    int64_t timestamp_ms;
    uint32_t generation; /* rejects pre-pause worker publications */
    medve_snn_pet_source_t pet; /* identity of brain producing this result */
    uint16_t battery_voltage_mv; /* measured mV, never percent */
    bool battery_voltage_real; /* calibrated ADC reading only */
    uint8_t microphone_level; /* raw PCM amplitude, not dB SPL */
    bool microphone_real; /* only true for fresh ES8311 RX PCM */
    bool ok;
} medve_snn_lab_result_t;

/* These functions must be called ONLY by the LVGL task.
 * Start is explicit and requires CONFIG_MEDVE_NATIVE_SNN_LAB=y.
 * Pause inhibits new inputs; PSRAM remains reserved for the lab
 * until reboot. No user brain is ever imported in this mode. */
bool medve_snn_lab_start(void);
void medve_snn_lab_pause(void);
bool medve_snn_lab_active(void);
bool medve_snn_lab_failed(void);
/* Visible pet is required for dual-LAB contact ownership. NONE
 * denotes a non-pet screen. It is ignored in the legacy single LAB. */
void medve_snn_lab_touch(medve_snn_pet_source_t visible_pet,bool pressed,
                         int32_t x,int32_t y,int64_t monotonic_ms);
bool medve_snn_lab_event(medve_reward_event_t event,
                          int64_t monotonic_ms);
/* LVGL owner selects which disposable brain advances each second.
 * Default single-brain LAB remains unchanged unless
 * CONFIG_MEDVE_NATIVE_SNN_DUAL_PET_LAB=y. */
void medve_snn_lab_select_pet(medve_snn_pet_source_t pet);
/* Source-tagged owner events are assigned to that animal's brain.
 * Anonymous events never authorize automatic mimicry. */
bool medve_snn_lab_pet_event(medve_snn_pet_source_t pet,
                               medve_reward_event_t event,int64_t ms);
int64_t medve_snn_lab_owner_activity_ms_for(medve_snn_pet_source_t pet);
/* UI-owner-only setter for a calibrated GPIO9 ADC measurement. */
void medve_snn_lab_set_voltage(uint16_t battery_mv,int64_t sample_ms);
/* UI-owner-only setter for a fresh real MEMS PCM16 mean amplitude.
 * No recording and no guess about spoken words, clap or sound event.
 */
void medve_snn_lab_set_sound(uint8_t level,int64_t sample_ms);
void medve_snn_lab_clear_sound(void); /* revoke producer-side sample */
/* Call once per LVGL event-loop iteration, not from a FreeRTOS timer. */
void medve_snn_lab_ui_tick(int64_t monotonic_ms);
bool medve_snn_lab_take(medve_snn_lab_result_t *out);
