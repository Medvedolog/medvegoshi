#include "amoled_v1_geometry.h"
#include "amoled_v1_audio_pins.h"

_Static_assert(MEDVE_V1_AUDIO_MCLK==16 && MEDVE_V1_AUDIO_BCLK==9 &&
               MEDVE_V1_AUDIO_WS==45 && MEDVE_V1_AUDIO_DOUT==8, "V1 I2S output pins");
_Static_assert(MEDVE_V1_AUDIO_PA==46 && MEDVE_V1_AUDIO_PA_OFF==0 &&
               MEDVE_V1_AUDIO_CODEC_I2C==0x18, "V1 active-high amp and codec");
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint8_t col[4], row[4];
    unsigned bytes;
    assert(medve_v1_qspi_word(2,0x2a)==0x02002a00);
    assert(medve_v1_qspi_word(0x32,0x2c)==0x32002c00);
    assert(medve_v1_window(0,432,367,447,col,row,&bytes));
    assert(!memcmp(col,(uint8_t[]){0,0,1,111},4));
    assert(!memcmp(row,(uint8_t[]){1,176,1,191},4));
    assert(bytes==11776);
    assert(medve_v1_window(367,447,367,447,col,row,&bytes) && bytes==2);
    assert(!medve_v1_window(0,0,367,16,col,row,&bytes));
    assert(!medve_v1_window(0,0,368,15,col,row,&bytes));
    assert(!medve_v1_window(0,-1,367,14,col,row,&bytes));
    assert(!medve_v1_window(10,0,9,15,col,row,&bytes));
    int32_t x,y;
    assert(medve_v1_contact((uint8_t[]){1,0,0,0,0},&x,&y) && x==0 && y==0);
    assert(medve_v1_contact((uint8_t[]){1,0x81,111,1,191},&x,&y) && x==367 && y==447);
    assert(!medve_v1_contact((uint8_t[]){1,0x81,112,1,191},&x,&y));
    assert(!medve_v1_contact((uint8_t[]){1,0x81,111,1,192},&x,&y));
    for (unsigned count=0;count<=2;count+=2)
        assert(!medve_v1_contact((uint8_t[]){count,0,0,0,0},&x,&y));
    for (unsigned event=1;event<=3;event+=2)
        assert(!medve_v1_contact((uint8_t[]){1,event<<6,0,0,0},&x,&y));
    puts("PASS: SH8601 packet words, RGB565 window and FT3168 portrait edges");
}
