#pragma once
#include <stdbool.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

/* Hardware-unverified N1 prototype. Called only when the explicit
 * MEDVE_NATIVE_AUDIO_SMOKE Kconfig switch is enabled. */
esp_err_t medve_es8311_play_smoke(i2c_master_bus_handle_t bus);

/* Optional Pip voice path: nonblocking UI producer and dedicated task.
 * Returns false if disabled/queue full, never sends audio from LVGL task.
 */
bool medve_audio_pip_start(i2c_master_bus_handle_t bus);
bool medve_audio_pip_enqueue(int sound);
