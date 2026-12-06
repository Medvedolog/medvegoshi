/*
 * MedveGoshi Native Pip journal v1.
 *
 * Layout of each 256-byte slot:
 *  0..3     magic "MGS1"
 *  4..5     format version = 1 (LE16)
 *  6..7     reserved = 0
 *  8..15    generation (LE64)
 * 16..19    embedded MGP1 record length (LE32, currently 151)
 * 20..23    CRC32 over header bytes 0..19 and MGP1 record
 * 24..174   MGP1 snapshot
 * 175..251  reserved (0xff)
 * 252..255  commit marker "DONE", written last by the future backend.
 *
 * No raw pet_t bytes. This is not a storage driver. The caller must
 * write the inactive slot, verify readback, and only then acknowledge.
 * A storage driver must not erase the selected valid slot.
 */
#include "pip_slots.h"
#include "pip_save.h"
#include <string.h>

enum { HEADER = 24, RECORD = 151, COMMIT_AT = PIP_SLOT_BYTES - 4 };
_Static_assert(HEADER + RECORD < COMMIT_AT, "Slot schema exceeds capacity");

static void le_write(uint8_t *out, uint64_t n, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) out[i] = (uint8_t)(n >> (8u * i));
}
static uint64_t le_read(const uint8_t *in, unsigned count)
{
    uint64_t n = 0;
    for (unsigned i = 0; i < count; ++i) n |= (uint64_t)in[i] << (8u * i);
    return n;
}

/* Concatenate selected metadata and actual MGP1 content to bind the
 * generation and record to one checksum; reserved bytes are ignored. */
static uint32_t slot_crc(const uint8_t image[PIP_SLOT_BYTES])
{
    uint8_t joined[20 + RECORD];
    memcpy(joined, image, 20);
    memcpy(joined + 20, image + HEADER, RECORD);
    return pip_save_crc32(joined, sizeof(joined));
}

static bool decode_one(const uint8_t raw[PIP_SLOT_BYTES],
                       pet_t *state, uint64_t *generation)
{
    if (memcmp(raw, "MGS1", 4) != 0 ||
        le_read(raw + 4, 2) != 1 || le_read(raw + 6, 2) != 0 ||
        le_read(raw + 16, 4) != RECORD ||
        memcmp(raw + COMMIT_AT, "DONE", 4) != 0 ||
        le_read(raw + 20, 4) != slot_crc(raw)) return false;

    /* MGP1 validates payload CRC and semantics before touching state. */
    pet_t candidate;
    if (!pip_save_decode(raw + HEADER, RECORD, &candidate)) return false;
    *state = candidate;
    *generation = le_read(raw + 8, 8);
    return true;
}

/* Serial-number arithmetic. Equal generations choose slot 0 for
 * deterministic recovery. Half-range ambiguity is resolved to slot 0.
 * A backend must avoid making > 2^63 unattended commits between reads.
 */
static bool newer(uint64_t a, uint64_t b)
{
    return a != b && (uint64_t)(a - b) < (UINT64_C(1) << 63);
}

pip_slots_latest_t pip_slots_choose(const uint8_t slots[2][PIP_SLOT_BYTES])
{
    pip_slots_latest_t best = {.found = false, .slot = PIP_SLOT_NONE};
    if (!slots) return best;

    for (uint8_t i = 0; i < PIP_SLOT_COUNT; ++i) {
        pet_t candidate;
        uint64_t generation;
        if (!decode_one(slots[i], &candidate, &generation)) continue;
        if (!best.found || newer(generation, best.generation)) {
            best.found = true;
            best.slot = i;
            best.generation = generation;
            best.state = candidate;
        }
    }
    return best;
}

bool pip_slots_prepare(const uint8_t slots[2][PIP_SLOT_BYTES],
                       const pet_t *state, uint8_t image[PIP_SLOT_BYTES],
                       uint8_t *target, uint64_t *generation)
{
    if (!slots || !state || !image || !target || !generation) return false;

    /* All writes happen to a private stack candidate until validated. */
    uint8_t candidate[PIP_SLOT_BYTES];
    memset(candidate, 0xff, sizeof(candidate));
    memcpy(candidate, "MGS1", 4);
    le_write(candidate + 4, 1, 2);
    le_write(candidate + 6, 0, 2);

    const pip_slots_latest_t latest = pip_slots_choose(slots);
    const uint8_t next = latest.found ? (uint8_t)(1 - latest.slot) : 0;
    const uint64_t seq = latest.found ? latest.generation + 1 : 1;
    le_write(candidate + 8, seq, 8);
    le_write(candidate + 16, RECORD, 4);
    if (pip_save_encode(state, candidate + HEADER, RECORD) != RECORD) return false;
    le_write(candidate + 20, slot_crc(candidate), 4);
    memcpy(candidate + COMMIT_AT, "DONE", 4);

    /* Decode again before returning an externally writable image. */
    pet_t verified;
    uint64_t verified_seq;
    if (!decode_one(candidate, &verified, &verified_seq) ||
        verified_seq != seq) return false;

    memcpy(image, candidate, sizeof(candidate));
    *target = next;
    *generation = seq;
    return true;
}
