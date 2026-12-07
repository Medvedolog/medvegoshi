/* ES3C28P 8MiB OPI PSRAM: explicit, read-only SNN provisioning.
 * This module is NOT called on startup by main/native_ui.
 * No LittleFS auto mounting, no Flash writes, no LVGL callbacks.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "snn_owner.h"

/* NULL when PSRAM is absent/insufficient or birth CRC/seed is wrong.
 * The caller must pass a source-generated MBI1 birth blueprint.
 * Can restore a validated CAPB brain via the separate owner API.
 */
medve_snn_owner_t *medve_native_snn_psram_create(
    const uint8_t *birth_blueprint,size_t birth_bytes);
