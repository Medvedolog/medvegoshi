/* SPIRAM-only allocator (NOT internal DRAM fallback).
 * A single allocation holds Cerebro, weights, CSR, time habits and
 * mutable traces. This code never starts a task or touches userdata.
 */
#include "snn_psram.h"
#include "esp_heap_caps.h"

static void *psram_alloc(size_t bytes,void *context)
{
    (void)context;
    return heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
}
static void psram_free(void *pointer,void *context)
{
    (void)context;
    heap_caps_free(pointer);
}
medve_snn_owner_t *medve_native_snn_psram_create(
    const uint8_t *birth_blueprint,size_t birth_bytes)
{
    medve_snn_birth_view_t birth;
    if(!medve_snn_birth_decode(birth_blueprint,birth_bytes,&birth))
        return NULL;
    const size_t required=medve_snn_owner_bytes_for_edges(birth.edges);
    if(!required ||
       heap_caps_get_largest_free_block(
           MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<required)return NULL;
    return medve_snn_owner_create(birth_blueprint,birth_bytes,
                                  psram_alloc,psram_free,NULL);
}
