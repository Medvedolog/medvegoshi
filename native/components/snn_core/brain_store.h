/* Per-animal brain.bin and brain.bak persistence for an ALREADY MOUNTED,
 * explicitly authorized filesystem. No automatic mount, format,
 * provisioning, import, startup writes, or MicroPython save deletion.
 *
 * Files are kept separate: <root>/pip/{brain.bin,brain.bak} and
 * <root>/ryska/{brain.bin,brain.bak}. Pet directories MUST already exist.
 * The caller must enforce the exact fresh partition profile before
 * invoking this low-level, portable POSIX I/O backend.
 *
 * Each public operation requires an entire 52,402-byte caller-owned
 * scratch buffer to avoid ESP32 task-stack exhaustion. No heap is used.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "brain_codec.h"

typedef enum {
    MEDVE_BRAIN_PIP = 0,
    MEDVE_BRAIN_RYSKA = 1,
    MEDVE_BRAIN_KARAMELKA = 2,
    MEDVE_BRAIN_CAPI, MEDVE_BRAIN_ELEFANTE, MEDVE_BRAIN_PATO,
    MEDVE_BRAIN_POLVO, MEDVE_BRAIN_CALOPSITA, MEDVE_BRAIN_GATO,
    MEDVE_BRAIN_ET, MEDVE_BRAIN_SAPINHO, MEDVE_BRAIN_GIRAFA,
    MEDVE_BRAIN_BJORNI, MEDVE_BRAIN_FENNEC, MEDVE_BRAIN_PET_COUNT
} medve_brain_pet_t;

/* Exact canonical path component, never an arbitrary user-controlled path. */
const char *medve_brain_pet_name(medve_brain_pet_t pet);
bool medve_brain_pet_find(const char *id, medve_brain_pet_t *out);

typedef enum {
    MEDVE_BRAIN_LOAD_IO_ERROR = 0,
    MEDVE_BRAIN_LOAD_EMPTY,
    MEDVE_BRAIN_LOAD_PRIMARY,
    MEDVE_BRAIN_LOAD_BACKUP,
    MEDVE_BRAIN_LOAD_CORRUPT
} medve_brain_load_result_t;

/* The destination is only changed if a fully validated CAPB snapshot
 * was read. A corrupt brain.bin can fall back to a valid brain.bak;
 * fallback never mutates disk or promotes the backup automatically.
 * scratch and destination must be distinct (not overlapping). */
medve_brain_load_result_t medve_brain_store_load(
    const char *root, medve_brain_pet_t pet,
    uint8_t *destination, size_t destination_bytes,
    uint8_t *scratch, size_t scratch_bytes);

/* Fail closed unless:
 *  - incoming payload validates as genuine CAPB v1;
 *  - pet directory exists already;
 *  - prior main and backup are each absent or valid;
 *  - there is no orphaned valid backup with a missing main.
 *
 * Writes brain.tmp -> verifies -> optionally copies validated previous
 * brain.bin to brain.bak.tmp -> verifies -> atomically renames backup
 * -> atomically renames brain.tmp to brain.bin.
 * A torn write or interrupted rename cannot authorize overwriting
 * invalid existing records. No export of original MicroPython bytes
 * occurs unless the caller explicitly supplies those bytes.
 */
bool medve_brain_store_save(
    const char *root, medve_brain_pet_t pet,
    const uint8_t *payload, size_t length,
    uint8_t *scratch, size_t scratch_bytes);
