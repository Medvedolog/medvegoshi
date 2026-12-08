/* ES3C28P battery input: ADC1_CH8/GPIO9, 200k/200k divider.
 * Voltage reading only. Never infer Li-ion state-of-charge or charging
 * from voltage without a board-calibrated fuel gauge and load state.
 * No automatic sampling in default builds.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t millivolts;
    bool calibrated;
} medve_board_battery_t;

/* Portable, exact x2 divider conversion; refuse saturated, absent or
 * nonsensical samples instead of inventing a percent reading. */
static inline bool medve_battery_pin_mv_to_cell(int pin_mv,
                                                uint16_t *cell_mv)
{
    if(!cell_mv || pin_mv < 250 || pin_mv > 2500)return false;
    *cell_mv=(uint16_t)(pin_mv*2);
    return true;
}

/* Return false if calibration/ADC failed. Caller owns UI task. */
bool medve_board_battery_init(void);
bool medve_board_battery_read(medve_board_battery_t *out);
