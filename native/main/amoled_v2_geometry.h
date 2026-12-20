#pragma once
#include "amoled_v1_geometry.h"

/* CO5300's glass offset belongs to CASET, never to CST820 coordinates. */
enum { MEDVE_V2_PANEL_X_GAP = 16, MEDVE_V2_DRAW_ROWS = 32,
       MEDVE_V2_DMA_BYTES = BOARD_LCD_WIDTH * MEDVE_V2_DRAW_ROWS * 2 };
static inline bool medve_v2_window(int x1, int y1, int x2, int y2,
                                   uint8_t col[4], uint8_t row[4], unsigned *bytes)
{
    if (!medve_v1_window_valid(x1,y1,x2,y2)) return false;
    col[0]=(x1+MEDVE_V2_PANEL_X_GAP)>>8; col[1]=x1+MEDVE_V2_PANEL_X_GAP;
    col[2]=(x2+MEDVE_V2_PANEL_X_GAP)>>8; col[3]=x2+MEDVE_V2_PANEL_X_GAP;
    row[0]=y1>>8; row[1]=y1;
    row[2]=y2>>8; row[3]=y2;
    *bytes=(unsigned)(x2-x1+1)*(y2-y1+1)*2;
    return true;
}

/* CST816S-family register 0x02 packet, as used for CST820 by Waveshare. */
static inline bool medve_v2_contact(const uint8_t raw[5], int32_t *x, int32_t *y)
{
    if (raw[0]!=1) return false;
    const int32_t px=((raw[1]&15)<<8)|raw[2], py=((raw[3]&15)<<8)|raw[4];
    if (px>=BOARD_LCD_WIDTH || py>=BOARD_LCD_HEIGHT) return false;
    *x=px; *y=py;
    return true;
}
