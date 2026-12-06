/*
 * Native Pip state: MGP1/CRC32 in NVS namespace medve_pip.
 * ESP-IDF NVS provides commit/recovery; no custom sectors or changes
 * to LittleFS. Refuse all access unless fresh OTA layout is verified.
 * No nvs_flash_erase() or automatic recovery format is performed.
 */
#include "pip_nvs.h"
#include "native_storage.h"
#include "pip_save.h"
#include "sdkconfig.h"
#include <stddef.h>
#include <stdint.h>

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "medve_pip_nvs";
static bool ready;

static bool setup(void)
{
    if (ready) return true;
    if (!medve_storage_fresh_layout_valid()) return false;
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        /* Do not erase existing NVS under any circumstances. */
        ESP_LOGE(TAG, "NVS init failed (no auto-erase): %s", esp_err_to_name(err));
        return false;
    }
    ready = true;
    return true;
}

bool medve_pip_nvs_available(void) { return setup(); }

medve_pip_save_status_t medve_pip_nvs_load_status(pet_t *state)
{
    if (!state || !setup()) return MEDVE_PIP_SAVE_UNAVAILABLE;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("medve_pip", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return MEDVE_PIP_SAVE_EMPTY;
    if (err != ESP_OK) return MEDVE_PIP_SAVE_UNAVAILABLE;

    uint8_t bytes[PIP_SAVE_MAX_BYTES];
    size_t size = sizeof(bytes);
    err = nvs_get_blob(handle, "state_v1", bytes, &size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return MEDVE_PIP_SAVE_EMPTY;
    /* An invalid blob, size mismatch, storage read error or unsupported
       version is NOT an empty save. Preserve existing flash for recovery. */
    if (err != ESP_OK || size == 0 || size > sizeof(bytes))
        return MEDVE_PIP_SAVE_INVALID;
    if (!pip_save_decode(bytes, size, state)) return MEDVE_PIP_SAVE_INVALID;
    return MEDVE_PIP_SAVE_VALID;
}

bool medve_pip_nvs_load(pet_t *state)
{
    return medve_pip_nvs_load_status(state) == MEDVE_PIP_SAVE_VALID;
}

bool medve_pip_nvs_save(const pet_t *state)
{
    if (!state || !setup()) return false;
    /* Enforce the fail-closed policy in the storage API as well as the UI:
       a future caller must not overwrite an invalid/unreadable record. */
    pet_t previous;
    medve_pip_save_status_t prior = medve_pip_nvs_load_status(&previous);
    if (prior != MEDVE_PIP_SAVE_VALID && prior != MEDVE_PIP_SAVE_EMPTY) {
        ESP_LOGE(TAG, "Pip NVS save refused: previous record unreadable");
        return false;
    }
    uint8_t bytes[PIP_SAVE_MAX_BYTES];
    size_t size = pip_save_encode(state, bytes, sizeof(bytes));
    if (!size) return false;
    nvs_handle_t handle;
    if (nvs_open("medve_pip", NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(handle, "state_v1", bytes, size);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Pip NVS commit failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}
#else
bool medve_pip_nvs_available(void) { return false; }
medve_pip_save_status_t medve_pip_nvs_load_status(pet_t *state)
{ (void)state; return MEDVE_PIP_SAVE_UNAVAILABLE; }
bool medve_pip_nvs_load(pet_t *state) { (void)state; return false; }
bool medve_pip_nvs_save(const pet_t *state) { (void)state; return false; }
#endif
