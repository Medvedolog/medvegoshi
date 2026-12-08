/*
 * Clean-install filesystem integration (disabled by default).
 *
 * Checks the physical partition map before opening a VFS mount.
 * ESP32 installation/migration tools must opt into the new layout;
 * the old MicroPython FAT/VFS is never mounted, erased or formatted.
 */
#include "native_storage.h"
#include "sdkconfig.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_littlefs.h"
#if CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
#include "fresh_layout.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

static const char *TAG = "medve_storage";
static bool mounted;

static bool matches(const esp_partition_t *p, const char *name,
                    uint32_t address, uint32_t length,
                    esp_partition_type_t type, esp_partition_subtype_t subtype)
{
    return p && p->address == address && p->size == length &&
           p->type == type && p->subtype == subtype &&
           !p->encrypted && strcmp(p->label, name) == 0;
}

bool medve_storage_fresh_layout_valid(void)
{
    const esp_partition_t *data = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS,
        "userdata");
    const esp_partition_t *ota0 = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0,
        "ota_0");
    const esp_partition_t *ota1 = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1,
        "ota_1");
    if (!matches(data, "userdata", 0x620000, 0x9E0000,
                 ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS) ||
        !matches(ota0, "ota_0", 0x20000, 0x300000,
                 ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0) ||
        !matches(ota1, "ota_1", 0x320000, 0x300000,
                 ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1)) {
        ESP_LOGE(TAG, "Clean-install partition profile not present; mount refused");
        return false;
    }
    return true;
}

bool medve_storage_mount_fresh(void)
{
    if (mounted) return true;
    if (!medve_storage_fresh_layout_valid()) return false;

    /* Failure must never erase data or silently create an empty FS. */
    const esp_vfs_littlefs_conf_t cfg = {
        .base_path = "/data",
        .partition_label = "userdata",
        .format_if_mount_failed = false,
        .dont_mount = false,
    };
    esp_err_t err = esp_vfs_littlefs_register(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LittleFS mount failed, no format attempted: %s",
                 esp_err_to_name(err));
        return false;
    }
    mounted = true;
    size_t total = 0, used = 0;
    if (esp_littlefs_info("userdata", &total, &used) == ESP_OK)
        ESP_LOGI(TAG, "LittleFS mounted at /data, used %u / %u bytes",
                 (unsigned)used, (unsigned)total);
    return true;
}
#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING || CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
static bool provision_erased_userdata(void)
{
    if (mounted || !medve_storage_fresh_layout_valid())
        return false;
    const esp_partition_t *data = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS,
        "userdata");
    if (!data) return false;

    /* Fail closed unless every byte belongs to a genuinely erased
       partition. Never format an existing or partially erased volume. */
    uint8_t block[1024];
    for (size_t offset = 0; offset < data->size; offset += sizeof(block)) {
#if CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
        /* Yield periodically while scanning the entire ~10 MiB partition. */
        if (offset && offset % (128 * 1024) == 0) vTaskDelay(1);
#endif
        if (esp_partition_read(data, offset, block, sizeof(block)) != ESP_OK)
            return false;
        for (size_t i = 0; i < sizeof(block); ++i) {
            if (block[i] != 0xff) {
                ESP_LOGW(TAG, "Userdata contains data: refusing provisioning");
                return false;
            }
        }
    }

    /* The caller authorizes this path; the full all-FF scan is final. */
    const esp_vfs_littlefs_conf_t cfg = {
        .base_path = "/data",
        .partition_label = "userdata",
        .format_if_mount_failed = true,
        .dont_mount = false,
    };
    esp_err_t err = esp_vfs_littlefs_register(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Explicit blank provisioning failed: %s",
                 esp_err_to_name(err));
        return false;
    }
    mounted = true;
    ESP_LOGI(TAG, "Explicit provisioning of blank userdata succeeded");
    return true;
}
#endif
bool medve_storage_provision_blank(bool user_confirmed)
{
#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING
    return user_confirmed && provision_erased_userdata();
#else
    (void)user_confirmed;
    return false;
#endif
}

#if CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
bool medve_storage_boot_oneclick(void)
{
    if (!medve_exact_fresh_table()) {
        ESP_LOGE(TAG, "Clean installation: exact partition map required");
        return false;
    }
    const bool ready = medve_storage_mount_fresh() || provision_erased_userdata();
    if (ready) ESP_LOGI(TAG, "MEDVE_ONECLICK_STORAGE_READY");
    else ESP_LOGE(TAG, "MEDVE_ONECLICK_STORAGE_FAILED: no further recovery attempted");
    return ready;
}
#endif
bool medve_storage_is_mounted(void) { return mounted; }
#else
bool medve_storage_fresh_layout_valid(void) { return false; }
bool medve_storage_provision_blank(bool user_confirmed) { (void)user_confirmed; return false; }
bool medve_storage_mount_fresh(void) { return false; }
bool medve_storage_is_mounted(void) { return false; }
#endif
