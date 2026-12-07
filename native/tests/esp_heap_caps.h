/* Host-only fake ESP-IDF heap capabilities, NOT part of firmware.
 * Used to assert no fallback to internal RAM when PSRAM unavailable.
 */
#pragma once
#include <stddef.h>
#define MALLOC_CAP_SPIRAM (1u<<10)
#define MALLOC_CAP_8BIT   (1u<<2)
void *heap_caps_malloc(size_t size,unsigned caps);
void heap_caps_free(void *memory);
size_t heap_caps_get_largest_free_block(unsigned caps);
