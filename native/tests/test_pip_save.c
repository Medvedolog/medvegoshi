/* Host-only destructive-input tests for the portable Pip snapshot codec.
 * No flash/NVS/filesystem writes; independent of ESP-IDF and hardware.
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pet.h"
#include "pip_save.h"

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void unchanged(const pet_t *state, const pet_t *reference)
{
    assert(memcmp(state, reference, sizeof(*state)) == 0);
}

static bool restored(const uint8_t *bytes, size_t count, const pet_t *expected)
{
    pet_t candidate = {0};
    if (!pip_save_decode(bytes, count, &candidate)) return false;
#define CHECK(field) assert(candidate.field == expected->field)
    CHECK(version); CHECK(last); CHECK(up_until);
    CHECK(food); CHECK(energy); CHECK(fun); CHECK(love); CHECK(walk);
    CHECK(day_mood); CHECK(annoy);
    CHECK(day); CHECK(steps_today); CHECK(rng);
    CHECK(asleep); CHECK(bedded); CHECK(charging);
    CHECK(bat); CHECK(after_mood); CHECK(after_why); CHECK(rare_mood);
    CHECK(pool); CHECK(hold); CHECK(cur); CHECK(prev); CHECK(slot);
    CHECK(day_base); CHECK(stride); CHECK(unseen);
    CHECK(after_until); CHECK(rare_at); CHECK(hold_since);
    CHECK(charge_since); CHECK(woke_at); CHECK(stuffed_at);
#undef CHECK
    return true;
}

static void reject(const uint8_t *data, size_t len, pet_t *dst, const pet_t *sentinel)
{
    assert(!pip_save_decode(data, len, dst));
    unchanged(dst, sentinel);
}

int main(void)
{
    /* Known CRC reference checks algorithm and polynomial/initial state. */
    assert(pip_save_crc32("", 0) == UINT32_C(0));
    assert(pip_save_crc32("123456789", 9) == UINT32_C(0xcbf43926));

    pet_t sample = {0};
    pet_init(&sample, INT64_C(1780000000), 0, UINT32_C(0x1234abcd));
    (void)pet_event(&sample, PET_FEED);
    (void)pet_event(&sample, PET_PLAY);
    (void)pet_event(&sample, PET_STROKE);
    pet_update(&sample, INT64_C(1780000042), 0);
    uint8_t data[PIP_SAVE_MAX_BYTES] = {0};
    const size_t size = pip_save_encode(&sample, data, sizeof(data));
    assert(size == 151);
    assert(memcmp(data, "MGP1", 4) == 0);
    assert(le32(data + 8) == size - PIP_SAVE_HEADER_BYTES);
    assert(pip_save_encode(&sample, data, size - 1) == 0);
    assert(restored(data, size, &sample));

    pet_t sentinel = {0};
    pet_init(&sentinel, INT64_C(1780000020), 0, 5678);
    pet_t dst = sentinel;
    for (size_t n = 0; n < size; ++n)
        reject(data, n, &dst, &sentinel); /* torn writes at every boundary */
    reject(data, size + 1, &dst, &sentinel);
    reject(NULL, size, &dst, &sentinel);

    uint8_t tampered[PIP_SAVE_MAX_BYTES];
    for (size_t i = 0; i < size; ++i) {
        memcpy(tampered, data, size);
        tampered[i] ^= 0x40; /* every one-byte corruption must be caught */
        reject(tampered, size, &dst, &sentinel);
    }

    /* Header modifications are invalid even if payload CRC is untouched. */
    memcpy(tampered, data, size);
    tampered[4] = 2;
    reject(tampered, size, &dst, &sentinel);
    memcpy(tampered, data, size);
    tampered[6] = 2;
    reject(tampered, size, &dst, &sentinel);
    memcpy(tampered, data, size);
    tampered[8] = 99;
    reject(tampered, size, &dst, &sentinel);

    /* State validation also happens before encoding. */
    pet_t bad = sample;
    bad.food = NAN;
    assert(pip_save_encode(&bad, data, sizeof(data)) == 0);
    bad = sample;
    bad.bedded = true;
    bad.asleep = false;
    assert(pip_save_encode(&bad, data, sizeof(data)) == 0);

    printf("Pip snapshot: v1 %zuB, %zu truncated lengths, %zu corruptions, CRC OK\n",
           size, size, size);
    return 0;
}
