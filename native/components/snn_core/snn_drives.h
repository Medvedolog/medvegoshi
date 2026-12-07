/* Exact companion/drives.py :: Drives seven x10 needs.
 * Pure C11; no RTC, allocator, heap, LVGL, ESP-IDF, NVS or sensor I/O.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { MEDVE_SNN_DRIVE_COUNT=7 };
typedef enum {
    MEDVE_DRIVE_HUNGER=0, MEDVE_DRIVE_ENERGY=1,
    MEDVE_DRIVE_MOOD=2, MEDVE_DRIVE_BOREDOM=3,
    MEDVE_DRIVE_AFFECTION=4, MEDVE_DRIVE_CURIOSITY=5,
    MEDVE_DRIVE_STRESS=6
} medve_snn_drive_id_t;
typedef struct {
    int16_t values[MEDVE_SNN_DRIVE_COUNT]; /* original x10 int16 */
    bool sleeping, interacted, affection_ever_60;
    uint32_t minutes;
    int32_t climate[4]; /* target mood, pull %, energy, curiosity */
} medve_snn_drives_t;

void medve_snn_drives_init(medve_snn_drives_t *d);
bool medve_snn_drives_add(medve_snn_drives_t *d,
                          medve_snn_drive_id_t drive, int32_t amount);
void medve_snn_drives_set_weather(medve_snn_drives_t *d,
                                  int32_t weather_index,
                                  bool has_temperature, int32_t temp_c);
bool medve_snn_drives_minute(medve_snn_drives_t *d);
bool medve_snn_drives_reward(medve_snn_drives_t *d, int32_t reward);
bool medve_snn_drives_get(const medve_snn_drives_t *d,
                          medve_snn_drive_id_t drive, int32_t *value);
bool medve_snn_drives_encoder_values(const medve_snn_drives_t *d,
                                     int32_t out[MEDVE_SNN_DRIVE_COUNT]);
