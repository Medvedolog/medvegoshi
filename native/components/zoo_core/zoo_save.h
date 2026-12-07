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

