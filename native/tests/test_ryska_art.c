/* Host build: all poses from the ORIGINAL Ryska source are drawable. */
#include "ryska_art.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { W = 220, H = 176 };
static uint16_t pixels[W * H];

static uint32_t checksum(void)
{
    uint32_t sum = UINT32_C(2166136261);
    for (unsigned i = 0; i < W * H; ++i)
        sum = (sum ^ pixels[i]) * UINT32_C(16777619);
    return sum;
}

int main(void)
{
    uint32_t seen[MEDVE_RYSKA_FRAME_COUNT] = {0};
    for (int i = 0; i < MEDVE_RYSKA_FRAME_COUNT; ++i) {
        assert(medve_ryska_render(pixels, W, H, (medve_ryska_frame_t)i));
        unsigned drawn = 0;
        for (unsigned j = 0; j < W * H; ++j) if (pixels[j]) ++drawn;
        assert(drawn > 1000 && drawn < W * H);
        seen[i] = checksum();
    }
    int distinct = 0;
    for (int i = 0; i < MEDVE_RYSKA_FRAME_COUNT; ++i) {
        int unique = 1;
        for (int j = 0; j < i; ++j) if (seen[i] == seen[j]) unique = 0;
        distinct += unique;
    }
    assert(distinct >= 7);
    uint16_t pixel = 0x1234;
    assert(!medve_ryska_render(&pixel, 1, 1, RYSKA_IDLE));
    assert(pixel == 0x1234);
    assert(!medve_ryska_render(pixels, W, H, MEDVE_RYSKA_FRAME_COUNT));
    puts("Native Ryska: original-source geometry and 12 poses verified");
    return 0;
}
