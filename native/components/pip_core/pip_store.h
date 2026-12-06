/* Two-sector, two-phase Pip state writer; portable C11.
 * Backend operates ONLY on its two own erase sectors, never the VFS.
 * No storage backends are connected to application startup yet.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pip_slots.h"

#define PIP_STORE_SECTOR_BYTES 4096u
#define PIP_STORE_COMMIT_OFFSET 252u

typedef struct {
    void *context;
    /* All offsets relative to the beginning of the dedicated store.
     * Each erase is exactly one 4-KiB sector; writes obey flash 1->0.
     * Return false for any partial transfer/error.
     */
    bool (*read)(void *context, uint32_t offset, void *dst, size_t count);
    bool (*write)(void *context, uint32_t offset, const void *src, size_t count);
    bool (*erase)(void *context, uint32_t offset, size_t count);
} pip_store_io_t;

typedef enum {
    PIP_STORE_OK = 0,
    PIP_STORE_EMPTY,
    PIP_STORE_IO_ERROR,
    PIP_STORE_INVALID_STATE,
    PIP_STORE_VERIFY_ERROR
} pip_store_result_t;

/* Load is strictly read-only; state is unchanged on EMPTY/IO errors. */
pip_store_result_t pip_store_load(const pip_store_io_t *io,
                                   pet_t *state, uint64_t *generation);
/* Requires dedicated, separately erasable sectors at offsets 0 and 4096.
 * Writes inactive sector only, verifies body before writing commit marker,
 * and verifies final committed record by reading it back. Incomplete writes
 * may still have been persisted on error; reload before retry.
 */
pip_store_result_t pip_store_commit(const pip_store_io_t *io,
                                     const pet_t *state,
                                     uint64_t *generation);
