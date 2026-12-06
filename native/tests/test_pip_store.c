/*
 * Power-loss simulation of a 2-sector NOR-flash journal.
 * Preserves 1->0 program rule and 4K erase granularity.
 * Runs on Linux; never connects to ESP-IDF or real flash.
 */
#include "pip_store.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { FLASH_BYTES = PIP_STORE_SECTOR_BYTES * 2,
       MAX_INTERRUPTS = PIP_STORE_SECTOR_BYTES +
                        PIP_STORE_COMMIT_OFFSET + 4 };
typedef struct {
    uint8_t bytes[FLASH_BYTES];
    int32_t budget; /* -1 unlimited; otherwise actions left before power cut */
    bool corrupt_next_write;
    unsigned erases[2];
} mock_flash_t;

static bool allowance(mock_flash_t *f)
{
    if (f->budget < 0) return true;
    if (f->budget == 0) return false;
    --f->budget;
    return true;
}

static bool mock_read(void *ctx, uint32_t offset, void *dst, size_t count)
{
    mock_flash_t *f = ctx;
    if ((uint64_t)offset + count > FLASH_BYTES) return false;
    memcpy(dst, f->bytes + offset, count);
    return true;
}

static bool mock_erase(void *ctx, uint32_t offset, size_t count)
{
    mock_flash_t *f = ctx;
    if (count != PIP_STORE_SECTOR_BYTES ||
        offset % PIP_STORE_SECTOR_BYTES ||
        (uint64_t)offset + count > FLASH_BYTES) return false;
    ++f->erases[offset / PIP_STORE_SECTOR_BYTES];
    for (size_t i = 0; i < count; ++i) {
        if (!allowance(f)) return false;
        f->bytes[offset + i] = 0xff;
    }
    return true;
}

static bool mock_write(void *ctx, uint32_t offset,
                       const void *input, size_t count)
{
    mock_flash_t *f = ctx;
    const uint8_t *in = input;
    if ((uint64_t)offset + count > FLASH_BYTES) return false;
    for (size_t i = 0; i < count; ++i) {
        if (!allowance(f)) return false;
        if ((f->bytes[offset + i] & in[i]) != in[i]) return false;
        f->bytes[offset + i] &= in[i];
    }
    if (f->corrupt_next_write && count > 0) {
        f->bytes[offset] ^= 0x01;
        f->corrupt_next_write = false;
    }
    return true;
}

static pip_store_io_t io_for(mock_flash_t *f)
{
    pip_store_io_t io = {
        .context = f,
        .read = mock_read,
        .erase = mock_erase,
        .write = mock_write,
    };
    return io;
}

int main(void)
{
    mock_flash_t flash;
    memset(&flash, 0xff, sizeof(flash.bytes));
    flash.budget = -1;
    flash.corrupt_next_write = false;
    memset(flash.erases, 0, sizeof(flash.erases));
    pip_store_io_t io = io_for(&flash);

    pet_t old = {0}, loaded = {0};
    pet_init(&old, INT64_C(1780000000), 0, UINT32_C(0x875412));
    uint64_t gen = 987;
    assert(pip_store_load(&io, &loaded, &gen) == PIP_STORE_EMPTY);
    assert(gen == 987); /* empty must not rewrite outputs */

    assert(pip_store_commit(&io, &old, &gen) == PIP_STORE_OK && gen == 1);
    assert(flash.erases[0] == 1 && flash.erases[1] == 0);
    assert(pip_store_load(&io, &loaded, &gen) == PIP_STORE_OK);
    assert(gen == 1 && loaded.food == old.food);

    pet_t next = old;
    (void)pet_event(&next, PET_PLAY);
    pet_update(&next, INT64_C(1780000060), 0);
    assert(next.fun != old.fun);

    /* Fail immediately after each individual NOR erase/program byte.
     * The previous committed slot 0 must never disappear.
     * Accept newer generation only when CRC and DONE are both valid.
     */
    for (int32_t budget = 0; budget < MAX_INTERRUPTS; ++budget) {
        mock_flash_t cut = flash;
        cut.budget = budget;
        pip_store_io_t cut_io = io_for(&cut);
        uint64_t written_gen = UINT64_C(8888);
        pip_store_result_t result = pip_store_commit(&cut_io, &next, &written_gen);
        assert(result != PIP_STORE_OK);
        assert(written_gen == UINT64_C(8888));
        cut.budget = -1;
        pet_t recovered = {0};
        uint64_t recovered_gen = 0;
        assert(pip_store_load(&cut_io, &recovered, &recovered_gen) ==
               PIP_STORE_OK);
        assert(recovered_gen == 1 || recovered_gen == 2);
        if (recovered_gen == 1) assert(recovered.fun == old.fun);
        else assert(recovered.fun == next.fun);
        assert(cut.erases[0] == 1); /* old slot never erased */
    }

    /* Successful second generation picks the other sector. */
    assert(pip_store_commit(&io, &next, &gen) == PIP_STORE_OK && gen == 2);
    assert(flash.erases[0] == 1 && flash.erases[1] == 1);
    assert(pip_store_load(&io, &loaded, &gen) == PIP_STORE_OK);
    assert(gen == 2 && loaded.fun == next.fun);

    /* Readback catches a successful-but-corrupt write before committing. */
    mock_flash_t corrupt = flash;
    corrupt.budget = -1;
    corrupt.corrupt_next_write = true;
    pip_store_io_t corrupt_io = io_for(&corrupt);
    assert(pip_store_commit(&corrupt_io, &old, NULL) ==
           PIP_STORE_VERIFY_ERROR);
    assert(pip_store_load(&corrupt_io, &loaded, &gen) == PIP_STORE_OK);
    assert(gen == 2 && loaded.fun == next.fun);

    /* Bad logical state cannot erase either physical sector. */
    pet_t bad = old;
    bad.food = -2.0f;
    unsigned erase_before_0 = flash.erases[0];
    unsigned erase_before_1 = flash.erases[1];
    assert(pip_store_commit(&io, &bad, NULL) == PIP_STORE_INVALID_STATE);
    assert(flash.erases[0] == erase_before_0 &&
           flash.erases[1] == erase_before_1);

    printf("Pip NOR flash mock OK: %u cut points, 4KiB sectors, readback, rollback.\n",
           (unsigned)MAX_INTERRUPTS);
    return 0;
}
