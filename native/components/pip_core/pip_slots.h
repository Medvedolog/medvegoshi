/* Two-slot, backend-neutral Pip snapshot journal.
 *
 * Pure C11; never opens or changes a partition. Storage backends must
 * preserve the previously selected slot when replacing the other.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pet.h"

#define PIP_SLOT_BYTES 256u
#define PIP_SLOT_COUNT 2u
#define PIP_SLOT_NONE 2u

typedef struct {
    bool found;
    uint8_t slot;        /* 0, 1, or PIP_SLOT_NONE */
    uint64_t generation; /* monotonically incremented; modulo 2^64 */
    pet_t state;
} pip_slots_latest_t;

/* Inspect exactly two 256-byte slots; invalid records are ignored.
 * Returns a value with found=false when neither is usable.
 */
pip_slots_latest_t pip_slots_choose(const uint8_t slots[2][PIP_SLOT_BYTES]);

/* Prepare complete image for the inactive slot.
 * Returns false if state invalid or output arguments unavailable.
 * No flash I/O; caller must perform write/verify in another layer.
 * On failure no destination or metadata is modified.
 */
bool pip_slots_prepare(const uint8_t slots[2][PIP_SLOT_BYTES],
                       const pet_t *state, uint8_t image[PIP_SLOT_BYTES],
                       uint8_t *target, uint64_t *generation);
