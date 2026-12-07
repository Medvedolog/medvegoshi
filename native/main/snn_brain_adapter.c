/* Board-level storage gate: never write to the legacy FAT partition.
 * This only targets an existing mounted, manually provisioned LittleFS
 * partition and never initiates formatting or mounting.
 */
#include "snn_brain_adapter.h"
#include "native_storage.h"
#include <errno.h>
#include <stdbool.h>
#include <sys/stat.h>

#ifndef MEDVE_BRAIN_ROOT
#define MEDVE_BRAIN_ROOT "/data/brains"
#endif

static bool allowed(void)
{
    return medve_storage_fresh_layout_valid() &&
           medve_storage_is_mounted();
}

static bool require_directory(const char *path)
{
    struct stat status;
    return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static bool mkdir_if_missing(const char *path)
{
    if (mkdir(path, 0700) == 0) return true;
    return errno == EEXIST && require_directory(path);
}

bool medve_native_brain_prepare(bool explicitly_authorized)
{
    if (!explicitly_authorized || !allowed()) return false;
    /* Existing userdata is never formatted. Create only dedicated
       pet paths and only on a user-authorized fresh installation. */
    return mkdir_if_missing(MEDVE_BRAIN_ROOT) &&
           mkdir_if_missing(MEDVE_BRAIN_ROOT "/pip") &&
           mkdir_if_missing(MEDVE_BRAIN_ROOT "/ryska");
}

medve_brain_load_result_t medve_native_brain_load(
    medve_brain_pet_t pet, uint8_t *dst, size_t capacity,
    uint8_t *scratch, size_t scratch_capacity)
{
    if (!allowed()) return MEDVE_BRAIN_LOAD_IO_ERROR;
    return medve_brain_store_load(MEDVE_BRAIN_ROOT, pet,
                                  dst, capacity, scratch, scratch_capacity);
}

bool medve_native_brain_save(
    medve_brain_pet_t pet, bool explicitly_authorized,
    const uint8_t *encoded, size_t bytes,
    uint8_t *scratch, size_t scratch_capacity)
{
    if (!explicitly_authorized || !allowed()) return false;
    return medve_brain_store_save(MEDVE_BRAIN_ROOT, pet,
                                  encoded, bytes, scratch, scratch_capacity);
}
