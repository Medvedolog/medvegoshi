#include <stddef.h>
#define MALLOC_CAP_SPIRAM 1u
#define MALLOC_CAP_8BIT 2u
void *heap_caps_malloc(size_t n,unsigned flags);
void heap_caps_free(void *p);
