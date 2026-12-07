/* Host regression of the REAL ESP-IDF NVS wrappers using a fake driver.
 * Verifies two isolated namespaces, missing/corrupt states and fail-closed
 * writes. Unlike a codec-only test, actual *_nvs.c is linked here.
 */
#include "pip_nvs.h"
#include "ryska_nvs.h"
#include "native_storage.h"
#include "nvs.h"
#include "pip_save.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    bool ns_exists, present, pending;
    unsigned char data[PIP_SAVE_MAX_BYTES];
    unsigned char staged[PIP_SAVE_MAX_BYTES];
    size_t size, staged_size;
} record_t;
static record_t records[2]; /* index 0 Pip, index 1 Ryska */
static bool fresh_layout;
static bool read_error;
static bool commit_error;
static unsigned init_calls, write_calls;

bool medve_storage_fresh_layout_valid(void) { return fresh_layout; }

esp_err_t nvs_flash_init(void) { ++init_calls; return ESP_OK; }

static int record_index(const char *name)
{
    if (!strcmp(name, "medve_pip")) return 0;
    if (!strcmp(name, "medve_ryska")) return 1;
    return -1;
}

esp_err_t nvs_open(const char *name, int mode, nvs_handle_t *out)
{
    const int idx = record_index(name);
    assert(idx >= 0);
    assert(mode == NVS_READONLY || mode == NVS_READWRITE);
    if (mode == NVS_READONLY && !records[idx].ns_exists)
        return ESP_ERR_NVS_NOT_FOUND;
    if (mode == NVS_READWRITE) records[idx].ns_exists = true;
    *out = idx + 1;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *data, size_t *size)
{
    assert(h >= 1 && h <= 2 && !strcmp(key, "state_v1"));
    if (read_error) return -91;
    const record_t *rec = &records[h - 1];
    if (!rec->present) return ESP_ERR_NVS_NOT_FOUND;
    if (*size < rec->size) {
        *size = rec->size;
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(data, rec->data, rec->size);
    *size = rec->size;
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t h, const char *key,
                       const void *data, size_t size)
{
    assert(h >= 1 && h <= 2 && !strcmp(key, "state_v1"));
    assert(size && size <= PIP_SAVE_MAX_BYTES);
    record_t *rec = &records[h - 1];
    memcpy(rec->staged, data, size);
    rec->staged_size = size;
    rec->pending = true;
    ++write_calls;
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(h >= 1 && h <= 2);
    if (commit_error) return -92;
    record_t *rec = &records[h - 1];
    assert(rec->pending);
    memcpy(rec->data, rec->staged, rec->staged_size);
    rec->size = rec->staged_size;
    rec->present = true;
    rec->pending = false;
    return ESP_OK;
}

void nvs_close(nvs_handle_t h)
{
    assert(h >= 1 && h <= 2);
    records[h - 1].pending = false; /* abandon failed transaction */
}

int main(void)
{
    pet_t pip = {0}, ryska = {0}, restored = {0}, sentinel = {0};
    pet_init(&pip, INT64_C(1780000000), 0, UINT32_C(0x4D454456));
    pet_init(&ryska, INT64_C(1780000000), 0, UINT32_C(0x5259534B));

    /* Without a verified partition map even first-time writes fail. */
    assert(medve_pip_nvs_load_status(&restored) ==
           MEDVE_PIP_SAVE_UNAVAILABLE);
    assert(medve_ryska_nvs_load_status(&restored) ==
           MEDVE_RYSKA_SAVE_UNAVAILABLE);
    assert(!medve_pip_nvs_save(&pip));
    assert(!medve_ryska_nvs_save(&ryska));
    assert(init_calls == 0 && write_calls == 0);

    fresh_layout = true;
    assert(medve_pip_nvs_load_status(&restored) == MEDVE_PIP_SAVE_EMPTY);
    assert(medve_ryska_nvs_load_status(&restored) == MEDVE_RYSKA_SAVE_EMPTY);
    assert(medve_ryska_nvs_save(&ryska));
    assert(records[1].present && !records[0].present);
    assert(medve_pip_nvs_load_status(&restored) == MEDVE_PIP_SAVE_EMPTY);
    assert(medve_pip_nvs_save(&pip));
    assert(records[0].present && records[1].present);

    assert(medve_pip_nvs_load_status(&restored) == MEDVE_PIP_SAVE_VALID);
    assert(restored.rng == pip.rng);
    assert(medve_ryska_nvs_load_status(&restored) == MEDVE_RYSKA_SAVE_VALID);
    assert(restored.rng == ryska.rng);
    assert(pip.rng != ryska.rng);

    /* A CRC-damaged Ryska snapshot is never replaced with a fresh pet.
       The *caller* must remain intact on a decode failure as well. */
    const unsigned before = write_calls;
    records[1].data[records[1].size - 1] ^= 0x40;
    sentinel = pip;
    restored = sentinel;
    assert(medve_ryska_nvs_load_status(&restored) == MEDVE_RYSKA_SAVE_INVALID);
    assert(restored.rng == sentinel.rng);
    assert(restored.last == sentinel.last);
    assert(restored.food == sentinel.food);
    assert(restored.energy == sentinel.energy);
    assert(!medve_ryska_nvs_save(&ryska));
    assert(write_calls == before);

    /* Pip continues to work, never writes to Ryska or depends on its state. */
    assert(medve_pip_nvs_save(&pip));
    assert(medve_pip_nvs_load_status(&restored) == MEDVE_PIP_SAVE_VALID);
    assert(restored.rng == pip.rng);

    /* Simulate NVS read failures: no format, no overwrite. */
    read_error = true;
    const unsigned after = write_calls;
    assert(medve_ryska_nvs_load_status(&restored) == MEDVE_RYSKA_SAVE_INVALID);
    assert(!medve_ryska_nvs_save(&ryska));
    assert(!medve_pip_nvs_save(&pip));
    assert(write_calls == after);
    read_error = false;

    /* Simulate an interrupted Pip commit: previous CRC record survives. */
    commit_error = true;
    assert(!medve_pip_nvs_save(&pip));
    commit_error = false;
    assert(medve_pip_nvs_load_status(&restored) == MEDVE_PIP_SAVE_VALID);
    assert(restored.rng == pip.rng);

    printf("NVS isolation: Pip + Ryska independent; corrupt/read/commit failures protected\n");
    return 0;
}
