/*
 * Experimental ESP-IDF partition backend for Pip's two-sector journal.
 * IMPORTANT: compiled only as an opt-in code path. Not enabled at boot.
 * Requires explicitly installed 128-KiB partition at 0xFE0000.
 * Cannot and will not write the existing legacy VFS.
 */
#include "pip_flash_adapter.h"
#include "sdkconfig.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if CONFIG_MEDVE_NATIVE_STORE_EXPERIMENTAL
#include "esp_partition.h"
#include "esp_log.h"

static const char *TAG = "medve_flash";
static const esp_partition_t *native_store;

static bool bounds(uint32_t offset, size_t count)
{
    /* Expose ONLY the first two 4KiB sectors of this partition. */
    return native_store &&
           (uint64_t)offset + count <= PIP_STORE_SECTOR_BYTES * 2u;
}

static bool storage_read(void *ctx, uint32_t offset, void *dst, size_t count)
{
    (void)ctx;
    return dst && bounds(offset, count) &&
        esp_partition_read(native_store, offset, dst, count) == ESP_OK;
}

static bool storage_write(void *ctx, uint32_t offset,
                          const void *src, size_t count)
{
    (void)ctx;
    return src && count && bounds(offset, count) &&
        /* 256-byte record bodies and 4-byte marker are word-aligned. */
        offset % 4u == 0 && count % 4u == 0 &&
        esp_partition_write(native_store, offset, src, count) == ESP_OK;
}

static bool storage_erase(void *ctx, uint32_t offset, size_t count)
{
    (void)ctx;
    return bounds(offset, count) &&
        count == PIP_STORE_SECTOR_BYTES &&
        offset % PIP_STORE_SECTOR_BYTES == 0 &&
        esp_partition_erase_range(native_store, offset, count) == ESP_OK;
}
#endif

bool medve_pip_flash_adapter_open(pip_store_io_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
#if CONFIG_MEDVE_NATIVE_STORE_EXPERIMENTAL
    /* Treat unexpected partition layouts as hard-stop (not fallback). */
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40,
        "native_store");
    if (!part || part->address != UINT32_C(0xfe0000) ||
        part->size != UINT32_C(0x20000) || part->encrypted) {
        ESP_LOGE(TAG, "Dedicated native_store partition missing/mismatched; access denied");
        return false;
    }
    native_store = part;
    out->context = NULL;
    out->read = storage_read;
    out->write = storage_write;
    out->erase = storage_erase;
    return true;
#else
    return false;
#endif
}
