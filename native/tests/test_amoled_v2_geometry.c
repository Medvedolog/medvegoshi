#include <assert.h>
#include <string.h>
#include "amoled_v2_geometry.h"

int main(void)
{
    uint8_t col[4],row[4];
    unsigned bytes=0;
    assert(medve_v2_window(0,0,367,15,col,row,&bytes));
    assert(bytes==368*16*2);
    assert(!memcmp(col,(uint8_t[]){0,16,1,127},4));
    assert(!memcmp(row,(uint8_t[]){0,0,0,15},4));
    assert(medve_v2_window(366,446,367,447,col,row,&bytes));
    assert(bytes==8);
    assert(!memcmp(col,(uint8_t[]){1,126,1,127},4));
    assert(!memcmp(row,(uint8_t[]){1,190,1,191},4));
    assert(!medve_v2_window(1,3,4,6,col,row,&bytes));
    int32_t x1=1,y1=3,x2=4,y2=6;
    medve_v1_round_area(&x1,&y1,&x2,&y2);
    assert(medve_v2_window(x1,y1,x2,y2,col,row,&bytes));
    assert(bytes==72);
    assert(!medve_v2_window(0,0,367,17,col,row,&bytes));
    assert(!medve_v2_window(366,446,369,447,col,row,&bytes));
    for (int iy=0;iy<=447;iy+=447) for (int ix=0;ix<=367;ix+=367) {
        int32_t x=-1,y=-1;
        uint8_t raw[]={1,(uint8_t)((ix>>8)|0x80),(uint8_t)ix,(uint8_t)(iy>>8),(uint8_t)iy};
        assert(medve_v2_contact(raw,&x,&y) && x==ix && y==iy);
        raw[0]=0;
        assert(!medve_v2_contact(raw,&x,&y));
    }
    int32_t x,y;
    assert(!medve_v2_contact((uint8_t[]){1,1,112,0,0},&x,&y)); /* x=368 */
    assert(!medve_v2_contact((uint8_t[]){2,0,0,0,0},&x,&y));
    return 0;
}
