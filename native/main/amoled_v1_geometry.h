#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BOARD_LCD_WIDTH 368
#define BOARD_LCD_HEIGHT 448
#define MEDVE_V1_DMA_BYTES (BOARD_LCD_WIDTH * 16 * 2)

static inline unsigned medve_v1_qspi_word(unsigned opcode,unsigned reg)
{
    return (opcode << 24) | (reg << 8);
}

/* LVGL supplies a clipped inclusive area, including its synthetic strip-height
 * probe. Both bounds stay on screen because width and height are even. */
_Static_assert(BOARD_LCD_WIDTH % 2 == 0 && BOARD_LCD_HEIGHT % 2 == 0,
               "SH8601 requires even panel dimensions");

static inline void medve_v1_round_area(int32_t *x1,int32_t *y1,
                                       int32_t *x2,int32_t *y2)
{
    *x1 &= ~1;
    *y1 &= ~1;
    *x2 |= 1;
    *y2 |= 1;
}

static inline bool medve_v1_window_valid(int x1,int y1,int x2,int y2)
{
    /* The panel requires even starts and even exclusive ends. LVGL and the
     * CASET/PASET commands here use inclusive ends instead. */
    return x1>=0 && y1>=0 && x2>=x1 && y2>=y1 &&
        x2<BOARD_LCD_WIDTH && y2<BOARD_LCD_HEIGHT &&
        ((x1|y1)&1)==0 && ((x2&y2)&1)==1 &&
        (unsigned)(x2-x1+1)*(y2-y1+1)*2<=MEDVE_V1_DMA_BYTES;
}

static inline bool medve_v1_window(int x1,int y1,int x2,int y2,
                                   uint8_t col[4],uint8_t row[4],unsigned *bytes)
{
    if (!medve_v1_window_valid(x1,y1,x2,y2)) return false;
    col[0]=x1>>8; col[1]=x1; col[2]=x2>>8; col[3]=x2;
    row[0]=y1>>8; row[1]=y1; row[2]=y2>>8; row[3]=y2;
    *bytes=(unsigned)(x2-x1+1)*(y2-y1+1)*2;
    return true;
}

static inline bool medve_v1_contact(const uint8_t raw[5],int32_t *x,int32_t *y)
{
    const unsigned event=raw[1]>>6;
    if ((raw[0]&15)!=1 || (event!=0 && event!=2)) return false;
    int32_t px=((raw[1]&15)<<8)|raw[2], py=((raw[3]&15)<<8)|raw[4];
    if (px>=BOARD_LCD_WIDTH || py>=BOARD_LCD_HEIGHT) return false;
    *x=px;*y=py;
    return true;
}
