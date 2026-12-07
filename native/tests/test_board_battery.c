#include "board_battery.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
int main(void)
{
    uint16_t cell=0x9aa9;
    assert(!medve_battery_pin_mv_to_cell(0,&cell));
    assert(!medve_battery_pin_mv_to_cell(249,&cell));
    assert(!medve_battery_pin_mv_to_cell(-1,&cell));
    assert(!medve_battery_pin_mv_to_cell(2501,&cell));
    assert(!medve_battery_pin_mv_to_cell(INT32_MAX,&cell));
    assert(cell==0x9aa9); /* failures must not clobber last value */
    assert(!medve_battery_pin_mv_to_cell(1000,NULL));
    assert(medve_battery_pin_mv_to_cell(250,&cell)&&cell==500);
    assert(medve_battery_pin_mv_to_cell(1850,&cell)&&cell==3700);
    assert(medve_battery_pin_mv_to_cell(2100,&cell)&&cell==4200);
    assert(medve_battery_pin_mv_to_cell(2500,&cell)&&cell==5000);
    for(int pin=250;pin<=2500;++pin){
        assert(medve_battery_pin_mv_to_cell(pin,&cell));
        assert(cell==pin*2);
    }
    puts("OK: 2:1 real battery ADC, valid calibrated millivolts only; no guessed SoC");
    return 0;
}
