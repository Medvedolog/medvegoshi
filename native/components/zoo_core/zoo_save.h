/* Versioned snapshots for the 12 generic Native Zoo adult actors.
 * Separate from Pip/Ryska, MicroPython saves and the neural brain.
 */
#pragma once
#include "zoo_care.h"
#include <stddef.h>

enum { MEDVE_ZOO_CARE_WIRE_BYTES = 56 };

bool medve_zoo_save_actor_supported(const char *actor_id);
size_t medve_zoo_save_encode(const char *actor_id, const medve_zoo_care_t *state,
                            uint8_t *out, size_t capacity);
/* Decode only the expected actor and leave state untouched on any failure. */
bool medve_zoo_save_decode(const char *actor_id, const uint8_t *bytes,
                           size_t length, medve_zoo_care_t *state);


#include "zoo_lifecycle.h"
enum { MEDVE_ZOO_RESIDENT_WIRE_BYTES = 72 };
/* Old MGZ1 care-only records decode as already adult: no lost care and no
 * surprise reset to an egg. The next normal save upgrades the same NVS key. */
size_t medve_zoo_resident_encode(const char *actor_id, const medve_zoo_care_t *care,
                               const medve_zoo_life_t *life, uint8_t *out, size_t capacity);
bool medve_zoo_resident_decode(const char *actor_id, const uint8_t *bytes, size_t length,
                              medve_zoo_care_t *care, medve_zoo_life_t *life);

/* MGZ3 adds the UTC timestamp to the same atomic record. Zero means unknown. */
enum { MEDVE_ZOO_TIMED_WIRE_BYTES = 80 };
size_t medve_zoo_timed_encode(const char *id, const medve_zoo_care_t *care,
    const medve_zoo_life_t *life, uint64_t epoch, uint8_t *out, size_t capacity);
bool medve_zoo_timed_decode(const char *id, const uint8_t *bytes, size_t length,
    medve_zoo_care_t *care, medve_zoo_life_t *life, uint64_t *epoch);
