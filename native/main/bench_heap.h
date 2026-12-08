#pragma once
#include "esp_heap_caps.h"
#include "esp_log.h"

/* Debug log only. Capability sets overlap, especially internal and DMA:
 * report independently, never add them. Minimum is since boot. */
static inline void medve_bench_heap_log(const char *tag,const char *where)
{
    static const struct { const char *name; uint32_t caps; } pools[]={
        {"internal",MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT},
        {"dma",MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA},
        {"psram",MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT},
    };
    for (unsigned i=0;i<sizeof pools/sizeof pools[0];++i) {
        multi_heap_info_t info;
        heap_caps_get_info(&info,pools[i].caps);
        ESP_LOGI(tag,"heap %s %s: free=%u min=%u largest=%u bytes",where,pools[i].name,
                 (unsigned)info.total_free_bytes,(unsigned)info.minimum_free_bytes,
                 (unsigned)info.largest_free_block);
    }
}
