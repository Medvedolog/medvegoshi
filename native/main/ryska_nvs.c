/* Native Ryska state: isolated ESP-IDF NVS namespace medve_ryska.
 * Shared portable snapshot wire format is intentional (pet_t MGP1/CRC32);
 * individual pets NEVER share an NVS key or namespace.
 *
 * Non-destructive: no erase, auto-format, or cross-pet migration.
 * Only enabled for the separately verified clean-install partition map.
 */
#include "ryska_nvs.h"
#include "native_storage.h"
#include "pip_save.h"
#include "sdkconfig.h"
#include <stddef.h>
#include <stdint.h>

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "medve_ryska_nvs";
static const char *const RYSKA_NAMESPACE = "medve_ryska";
static const char *const RYSKA_KEY = "state_v1";
static bool ready;

static bool setup(void)
{
    if (ready) return true;
    if (!medve_storage_fresh_layout_valid()) return false;
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        /* Never call nvs_flash_erase() on unexpected NVS errors. */
        ESP_LOGE(TAG, "NVS init failed (no erase): %s", esp_err_to_name(err));
        return false;
    }
    ready = true;
    return true;
}

medve_ryska_save_status_t medve_ryska_nvs_load_status(pet_t *state)
{
    if (!state || !setup()) return MEDVE_RYSKA_SAVE_UNAVAILABLE;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(RYSKA_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return MEDVE_RYSKA_SAVE_EMPTY;
    if (err != ESP_OK) return MEDVE_RYSKA_SAVE_UNAVAILABLE;

    uint8_t bytes[PIP_SAVE_MAX_BYTES];
    size_t size = sizeof(bytes);
    err = nvs_get_blob(handle, RYSKA_KEY, bytes, &size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return MEDVE_RYSKA_SAVE_EMPTY;
    if (err != ESP_OK || size == 0 || size > sizeof(bytes))
        return MEDVE_RYSKA_SAVE_INVALID;

    /* pip_save_decode() validates version, exact length, CRC, bounds,
       temporal invariants and all fields before modifying *state. */
    if (!pip_save_decode(bytes, size, state))
        return MEDVE_RYSKA_SAVE_INVALID;
    return MEDVE_RYSKA_SAVE_VALID;
}

bool medve_ryska_nvs_save(const pet_t *state)
{
    if (!state || !setup()) return false;

    /* Fail closed even when called outside the Ryska screen: never
       overwrite a corrupt, unsupported or unreadable older record. */
    pet_t previous;
    medve_ryska_save_status_t prior =
        medve_ryska_nvs_load_status(&previous);
    if (prior != MEDVE_RYSKA_SAVE_EMPTY &&
        prior != MEDVE_RYSKA_SAVE_VALID) {
        ESP_LOGE(TAG, "Ryska save refused: unreadable existing state");
        return false;
    }

    uint8_t bytes[PIP_SAVE_MAX_BYTES];
    const size_t size = pip_save_encode(state, bytes, sizeof(bytes));
    if (size == 0) return false;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(RYSKA_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return false;
    err = nvs_set_blob(handle, RYSKA_KEY, bytes, size);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Ryska NVS commit failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}
#else
medve_ryska_save_status_t medve_ryska_nvs_load_status(pet_t *state)
{
    (void)state;
    return MEDVE_RYSKA_SAVE_UNAVAILABLE;
}
bool medve_ryska_nvs_save(const pet_t *state)
{
    (void)state;
    return false;
}
#endif
