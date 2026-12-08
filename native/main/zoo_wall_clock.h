#pragma once
#include "zoo_lifecycle.h"

typedef struct {
    uint64_t epoch;
    unsigned hour, minute;
    bool weekend;
    medve_zoo_life_clock_t phase;
} medve_zoo_wall_clock_t;

/* Defaulting to the Unix epoch must not simulate a date. A runtime time
 * provider must set both system UTC and, if desired, the TZ environment. */
medve_zoo_wall_clock_t medve_zoo_wall_clock_read(void);
bool medve_zoo_epoch_usable(uint64_t epoch);

typedef struct {
    int year, month, day, hour, minute, utc_offset_min;
} medve_zoo_calendar_t;

unsigned medve_zoo_calendar_month_days(int year,int month);
bool medve_zoo_calendar_to_epoch(const medve_zoo_calendar_t *date,uint64_t *epoch);
/* Explicit confirmation in the Zoo menu is the only caller that sets time.
 * It does not initialize or write Flash, Wi-Fi, or an external RTC. */
bool medve_zoo_wall_clock_set(const medve_zoo_calendar_t *date);
bool medve_zoo_wall_clock_get(medve_zoo_calendar_t *date);
