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
    assert(!medve_v1_window(367,447,367,447,col,row,&bytes));
    int32_t x1=367,y1=447,x2=367,y2=447;
    medve_v1_round_area(&x1,&y1,&x2,&y2);
    assert(x1==366 && y1==446 && x2==367 && y2==447);
    assert(medve_v1_window(x1,y1,x2,y2,col,row,&bytes) && bytes==8);
    assert(!medve_v1_window(1,0,3,1,col,row,&bytes));
    assert(!medve_v1_window(0,1,3,3,col,row,&bytes));
    assert(!medve_v1_window(0,0,2,1,col,row,&bytes));
    assert(!medve_v1_window(0,0,3,2,col,row,&bytes));

    /* LVGL 9.3 get_max_row invokes the rounder for its synthetic capacity
       probe. Model that loop for every even width, including odd capacities. */
    for (int w=2;w<=BOARD_LCD_WIDTH;w+=2) {
        const int cap=MEDVE_V1_DMA_BYTES/(2*w);
        const int h=BOARD_LCD_HEIGHT-2;
        const int max_row=cap<h ? cap : h;
        int n=max_row,strip;
        do {
            int32_t probe_x1=0,probe_y1=0,probe_x2=0,probe_y2=n-1;
            medve_v1_round_area(&probe_x1,&probe_y1,&probe_x2,&probe_y2);
            strip=probe_y2+1;
            --n;
        } while (strip>max_row && n>0);
        assert(strip==(max_row&~1));
        for (int top=2;top<BOARD_LCD_HEIGHT;top+=strip) {
            const int bottom=top+strip-1;
            const int last=bottom<BOARD_LCD_HEIGHT ? bottom : BOARD_LCD_HEIGHT-1;
            assert(medve_v1_window(0,top,w-1,last,col,row,&bytes));
            assert(bytes==(unsigned)(2*w*(last-top+1)));
        }
    }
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
