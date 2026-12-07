/* Compile actual snn_psram.c against fake ESP heap capabilities.
 * The C allocator must fail closed instead of silently consuming
 * scarce ESP32-S3 internal DRAM when PSRAM is absent/full.
 */
#include "snn_psram.h"
#include "esp_heap_caps.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int allocations, releases, invalid_caps;
static size_t available;

void *heap_caps_malloc(size_t bytes,unsigned caps)
{
    if(caps!=(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)){
        invalid_caps++;
        return NULL;
    }
    if(bytes>available)return NULL;
    allocations++;
    return malloc(bytes);
}
void heap_caps_free(void *memory)
{
    releases++;
    free(memory);
}
size_t heap_caps_get_largest_free_block(unsigned caps)
{
    if(caps!=(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)){
        invalid_caps++;
        return 0;
    }
    return available;
}
int main(int argc,char **argv)
{
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long length=ftell(f);
    assert(length>0&&length<100000);
    assert(!fseek(f,0,SEEK_SET));
    unsigned char *birth=malloc((size_t)length);
    assert(birth&&fread(birth,1,(size_t)length,f)==(size_t)length);
    assert(!fclose(f));
    available=0;
    assert(!medve_native_snn_psram_create(birth,(size_t)length));
    assert(allocations==0);
    available=64*1024;
    assert(!medve_native_snn_psram_create(birth,(size_t)length));
    assert(allocations==0);
    available=8*1024*1024;
    medve_snn_owner_t *one=medve_native_snn_psram_create(
        birth,(size_t)length);
    assert(one);
    assert(medve_snn_owner_used_bytes(one)>64*1024);
    assert(allocations==1);
    medve_snn_owner_destroy(one);
    assert(releases==1);

    birth[length-1]^=1;
    assert(!medve_native_snn_psram_create(birth,(size_t)length));
    assert(allocations==1 && releases==1 && invalid_caps==0);
    free(birth);
    puts("OK: actual ESP32 PSRAM wrapper requests SPIRAM|8BIT only; "
         "missing/full memory and bad CRC refuse allocation");
    return 0;
}
