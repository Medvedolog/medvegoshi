/* Native Zoo adult NVS, only with the verified fresh partition profile.
 * The UI owner task must serialize these operations. No MicroPython import or erase.
 */
#pragma once
#include "zoo_save.h"

typedef enum {
    MEDVE_ZOO_SAVE_UNAVAILABLE=0, MEDVE_ZOO_SAVE_EMPTY,
    MEDVE_ZOO_SAVE_VALID, MEDVE_ZOO_SAVE_INVALID
} medve_zoo_save_status_t;

/* A corrupt, wrong-actor or unreadable record is not an empty slot.
 * Only VALID changes *state. Save rechecks prior state even if caller did not. */
medve_zoo_save_status_t medve_zoo_nvs_load_status(const char *actor_id,
                                                  medve_zoo_care_t *state, medve_zoo_life_t *life, uint64_t *epoch);
bool medve_zoo_nvs_save(const char *actor_id,const medve_zoo_care_t *state, const medve_zoo_life_t *life, uint64_t epoch);


enum { MEDVE_ZOO_SURPRISE_ID_BYTES=16 };
/* EMPTY: no pending egg; VALID: exact stable ID in out. */
medve_zoo_save_status_t medve_zoo_surprise_load(char out[MEDVE_ZOO_SURPRISE_ID_BYTES]);
bool medve_zoo_surprise_slot_empty(const char *id);
bool medve_zoo_surprise_reserve(const char *id);
bool medve_zoo_surprise_finish(const char *id);
