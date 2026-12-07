/* Ryska independent saved state: NVS namespace medve_ryska.
 * Payload uses the validated portable MGP1/CRC32 pet_t codec.
 * Never accesses medve_pip. Writes require the verified fresh layout.
 */
#pragma once
#include <stdbool.h>
#include "pet.h"

typedef enum {
    MEDVE_RYSKA_SAVE_UNAVAILABLE = 0,
    MEDVE_RYSKA_SAVE_EMPTY,
    MEDVE_RYSKA_SAVE_VALID,
    MEDVE_RYSKA_SAVE_INVALID,
} medve_ryska_save_status_t;

/* Load is transactional: invalid input never changes *state. */
medve_ryska_save_status_t medve_ryska_nvs_load_status(pet_t *state);
/* Refuses an invalid old record, even if a caller skipped load_status. */
bool medve_ryska_nvs_save(const pet_t *state);
