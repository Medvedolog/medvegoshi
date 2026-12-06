/* Host-only two-slot Pip journal recovery suite.
 * No disk/Flash operations; simulates interrupted writes at every byte.
 */
#include "pip_slots.h"
#include "pip_save.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void store(uint8_t slots[2][PIP_SLOT_BYTES], const pet_t *state,
                  uint8_t expected_slot, uint64_t expected_generation)
{
    uint8_t image[PIP_SLOT_BYTES];
    uint8_t target = 99;
    uint64_t generation = 0;
    assert(pip_slots_prepare((const uint8_t (*)[PIP_SLOT_BYTES])slots,
                             state, image, &target, &generation));
    assert(target == expected_slot);
    assert(generation == expected_generation);
    memcpy(slots[target], image, sizeof(image));
    pip_slots_latest_t selected =
        pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])slots);
    assert(selected.found && selected.slot == target);
    assert(selected.generation == generation);
    assert(selected.state.food == state->food);
    assert(selected.state.last == state->last);
}

int main(void)
{
    uint8_t slots[2][PIP_SLOT_BYTES];
    memset(slots, 0xff, sizeof(slots));
    assert(!pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])slots).found);

    pet_t first = {0};
    pet_init(&first, INT64_C(1780000000), 0, UINT32_C(0x875412));
    store(slots, &first, 0, 1);

    pet_t second = first;
    (void)pet_event(&second, PET_PLAY);
    pet_update(&second, INT64_C(1780000060), 0);

    uint8_t image[PIP_SLOT_BYTES], target = PIP_SLOT_NONE;
    uint64_t generation = 0;
    assert(pip_slots_prepare((const uint8_t (*)[PIP_SLOT_BYTES])slots,
                             &second, image, &target, &generation));
    assert(target == 1 && generation == 2);

    /* Recovery after each possible prefix of a torn write of inactive
     * slot, including complete payload without the final commit marker.
     * The last known-good first slot must never be lost. */
    for (size_t cut = 0; cut < PIP_SLOT_BYTES; ++cut) {
        uint8_t simulated[2][PIP_SLOT_BYTES];
        memcpy(simulated, slots, sizeof(simulated));
        memcpy(simulated[target], image, cut);
        pip_slots_latest_t recovered =
            pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])simulated);
        assert(recovered.found);
        assert(recovered.slot == 0);
        assert(recovered.generation == 1);
        assert(recovered.state.food == first.food);
    }

    /* A completed write publishes the new state and generation. */
    memcpy(slots[target], image, sizeof(image));
    pip_slots_latest_t latest =
        pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])slots);
    assert(latest.found && latest.slot == 1 && latest.generation == 2);
    assert(latest.state.fun == second.fun);

    /* Subsequent interrupted rewrite of old but still valid slot: the
     * newest complete slot must remain the recovery source. */
    pet_t third = second;
    (void)pet_event(&third, PET_FEED);
    assert(pip_slots_prepare((const uint8_t (*)[PIP_SLOT_BYTES])slots,
                             &third, image, &target, &generation));
    assert(target == 0 && generation == 3);
    for (size_t cut = 0; cut < PIP_SLOT_BYTES; ++cut) {
        uint8_t simulated[2][PIP_SLOT_BYTES];
        memcpy(simulated, slots, sizeof(simulated));
        memcpy(simulated[target], image, cut);
        pip_slots_latest_t recovered =
            pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])simulated);
        assert(recovered.found);
        if (recovered.generation == 3) {
            assert(recovered.state.fun == third.fun);
            /* A fully checksummed and committed new record is acceptable
             * even before the mock byte-copy finishes, but never torn. */
            assert(recovered.state.food == third.food);
        } else {
            assert(recovered.state.fun == second.fun);
            assert(recovered.generation == 2);
            assert(recovered.slot == 1);
        }
    }

    store(slots, &third, 0, 3);

    /* Damaging the newest slot must fall back to the older valid record. */
    slots[0][31] ^= 0x80;
    latest = pip_slots_choose((const uint8_t (*)[PIP_SLOT_BYTES])slots);
    assert(latest.found && latest.slot == 1 && latest.generation == 2);

    /* Invalid state cannot replace any caller-owned output or metadata. */
    uint8_t unchanged[PIP_SLOT_BYTES];
    memset(unchanged, 0xa5, sizeof(unchanged));
    uint8_t original[PIP_SLOT_BYTES];
    memcpy(original, unchanged, sizeof(original));
    pet_t invalid = first;
    invalid.food = -5.0f;
    uint8_t unused_target = 77;
    uint64_t unused_generation = UINT64_C(12345);
    assert(!pip_slots_prepare((const uint8_t (*)[PIP_SLOT_BYTES])slots,
                              &invalid, unchanged,
                              &unused_target, &unused_generation));
    assert(memcmp(unchanged, original, sizeof(original)) == 0);
    assert(unused_target == 77 && unused_generation == UINT64_C(12345));

    puts("Pip two-slot journal OK: 2 x 255 torn-write cuts, fallback and CRC.");
    return 0;
}
