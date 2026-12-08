/* Strict, read-only validator shared by Zoo NVS and clean provisioning. */
#pragma once
#include "esp_partition.h"
#include <stdbool.h>
#include <string.h>

static inline bool medve_exact_fresh_table(void)
{
    static const struct {
        const char *label;
        uint32_t address, size;
        esp_partition_type_t type;
        esp_partition_subtype_t subtype;
    } wanted[]={
        {"nvs",      0x9000, 0x6000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS},
        {"otadata",  0xf000, 0x2000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA},
        {"phy_init", 0x11000,0x1000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY},
        {"ota_0",    0x20000,0x300000,ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0},
        {"ota_1",    0x320000,0x300000,ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1},
        {"userdata", 0x620000,0x9E0000,ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_LITTLEFS},
    };
    const size_t count=sizeof wanted/sizeof wanted[0];
    unsigned seen=0;
    esp_partition_iterator_t it=esp_partition_find(ESP_PARTITION_TYPE_ANY,
                                                    ESP_PARTITION_SUBTYPE_ANY,NULL);
    while (it) {
        const esp_partition_t *p=esp_partition_get(it);
        size_t i=0;
        if (p && !p->encrypted && !p->readonly) {
            for (;i<count;++i)
                if (p->type==wanted[i].type && p->subtype==wanted[i].subtype &&
                    p->address==wanted[i].address && p->size==wanted[i].size &&
                    !strcmp(p->label,wanted[i].label)) break;
        } else {
            i=count;
        }
        if (i==count || (seen & (1u<<i))) {
            esp_partition_iterator_release(it);
            return false;
        }
        seen |= 1u<<i;
        it=esp_partition_next(it);
    }
    return seen==(1u<<count)-1u;
}
