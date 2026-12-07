/* ESP-IDF barrier around the portable CAPB brain store.
 * No filesystem mount/erase in these routines. Writes require explicit
 * authorization AND the exact verified fresh layout AND mounted LittleFS.
 * Never invoked automatically on boot or by the current pet UI.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "brain_store.h"

bool medve_native_brain_prepare(bool explicitly_authorized);
medve_brain_load_result_t medve_native_brain_load(
    medve_brain_pet_t pet, uint8_t *dst, size_t capacity,
    uint8_t *scratch, size_t scratch_capacity);
bool medve_native_brain_save(
    medve_brain_pet_t pet, bool explicitly_authorized,
    const uint8_t *encoded, size_t bytes,
    uint8_t *scratch, size_t scratch_capacity);
