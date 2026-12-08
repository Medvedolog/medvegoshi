/* Host-only shim for testing zoo_nvs.c's complete partition table gate. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef unsigned esp_partition_type_t;
typedef unsigned esp_partition_subtype_t;
typedef unsigned esp_partition_iterator_t;

#define ESP_PARTITION_TYPE_APP 0
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_TYPE_ANY 0xff
#define ESP_PARTITION_SUBTYPE_ANY 0xff
#define ESP_PARTITION_SUBTYPE_APP_OTA_0 0x10
#define ESP_PARTITION_SUBTYPE_APP_OTA_1 0x11
#define ESP_PARTITION_SUBTYPE_DATA_OTA 0
#define ESP_PARTITION_SUBTYPE_DATA_PHY 1
#define ESP_PARTITION_SUBTYPE_DATA_NVS 2
#define ESP_PARTITION_SUBTYPE_DATA_LITTLEFS 0x83

typedef struct {
    const char *label;
    uint32_t address, size;
    esp_partition_type_t type;
    esp_partition_subtype_t subtype;
    bool encrypted, readonly;
} esp_partition_t;

esp_partition_iterator_t esp_partition_find(esp_partition_type_t type,
                                             esp_partition_subtype_t subtype,
                                             const char *label);
const esp_partition_t *esp_partition_get(esp_partition_iterator_t it);
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it);
void esp_partition_iterator_release(esp_partition_iterator_t it);

#include <stddef.h>
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type,
                                  esp_partition_subtype_t subtype, const char *label);
int esp_partition_read(const esp_partition_t *partition, size_t offset,
                       void *data, size_t length);
