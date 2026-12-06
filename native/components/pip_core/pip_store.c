/*
 * MedveGoshi Native N2f — backend-neutral safe two-sector store.
 * A 256-byte record lives at the beginning of EACH erase sector.
 * The other 3840 bytes are unused. Active slot is never erased.
 *
 * Write ordering:
 *   1 read both slots (must be able to read both; do not overwrite blind)
 *   2 generate next image from the latest complete record
 *   3 erase INACTIVE 4-KiB sector
 *   4 write bytes [0..251] of new record (commit remains 0xff)
 *   5 read back and compare the entire 252-byte record body
 *   6 write terminal four-byte "DONE" marker
 *   7 read back all 256 and independently validate newest generation.
 *
 * Backend must use two physically distinct erase blocks. Power failure
 * during step 6 may already have committed a valid new record. The
 * caller should always read again after an ambiguous error, never blindly
 * retry with an assumed sequence number.
 */
#include "pip_store.h"
#include <string.h>

static bool good_io(const pip_store_io_t *io)
{
    return io && io->read && io->write && io->erase;
}

static bool load_raw(const pip_store_io_t *io,
                     uint8_t raw[2][PIP_SLOT_BYTES])
{
    for (unsigned i = 0; i < PIP_SLOT_COUNT; ++i) {
        if (!io->read(io->context, i * PIP_STORE_SECTOR_BYTES,
                      raw[i], PIP_SLOT_BYTES)) return false;
    }
    return true;
}

pip_store_result_t pip_store_load(const pip_store_io_t *io,
                                   pet_t *state, uint64_t *generation)
{
    if (!good_io(io) || !state) return PIP_STORE_IO_ERROR;
    uint8_t raw[2][PIP_SLOT_BYTES];
    if (!load_raw(io, raw)) return PIP_STORE_IO_ERROR;
    const pip_slots_latest_t selected = pip_slots_choose(
        (const uint8_t (*)[PIP_SLOT_BYTES])raw);
    if (!selected.found) return PIP_STORE_EMPTY;
    *state = selected.state;
    if (generation) *generation = selected.generation;
    return PIP_STORE_OK;
}

pip_store_result_t pip_store_commit(const pip_store_io_t *io,
                                     const pet_t *state,
                                     uint64_t *generation)
{
    if (!good_io(io) || !state) return PIP_STORE_IO_ERROR;
    uint8_t raw[2][PIP_SLOT_BYTES];
    if (!load_raw(io, raw)) return PIP_STORE_IO_ERROR;

    uint8_t image[PIP_SLOT_BYTES];
    uint8_t target = PIP_SLOT_NONE;
    uint64_t seq = 0;
    if (!pip_slots_prepare((const uint8_t (*)[PIP_SLOT_BYTES])raw,
                           state, image, &target, &seq))
        return PIP_STORE_INVALID_STATE;
    if (target >= PIP_SLOT_COUNT) return PIP_STORE_VERIFY_ERROR;

    uint32_t base = target * PIP_STORE_SECTOR_BYTES;
    if (!io->erase(io->context, base, PIP_STORE_SECTOR_BYTES))
        return PIP_STORE_IO_ERROR;

    /* Body written with no commit marker. The flash remains at 0xff
       in [252..255] until it passes the first readback verification. */
    if (!io->write(io->context, base, image, PIP_STORE_COMMIT_OFFSET))
        return PIP_STORE_IO_ERROR;

    uint8_t check[PIP_SLOT_BYTES];
    if (!io->read(io->context, base, check, sizeof(check)))
        return PIP_STORE_IO_ERROR;
    if (memcmp(check, image, PIP_STORE_COMMIT_OFFSET) != 0 ||
        memcmp(check + PIP_STORE_COMMIT_OFFSET, "\xff\xff\xff\xff", 4) != 0)
        return PIP_STORE_VERIFY_ERROR;

    if (!io->write(io->context, base + PIP_STORE_COMMIT_OFFSET,
                   image + PIP_STORE_COMMIT_OFFSET, 4))
        return PIP_STORE_IO_ERROR;
    if (!io->read(io->context, base, check, sizeof(check)))
        return PIP_STORE_IO_ERROR;
    if (memcmp(check, image, sizeof(check)) != 0)
        return PIP_STORE_VERIFY_ERROR;

    /* Re-evaluate the independent journal selection after final verify.
       In particular, do not claim a save when an earlier valid record
       from a different generation remains the selected source. */
    memcpy(raw[target], check, sizeof(check));
    const pip_slots_latest_t selected = pip_slots_choose(
        (const uint8_t (*)[PIP_SLOT_BYTES])raw);
    if (!selected.found || selected.slot != target ||
        selected.generation != seq)
        return PIP_STORE_VERIFY_ERROR;
    if (generation) *generation = seq;
    return PIP_STORE_OK;
}
