#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "zoo_wall_clock.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

static time_t simulated;
static bool refuse;
static unsigned writes;
time_t __wrap_time(time_t *);
time_t __wrap_time(time_t *out)
{
    if (out) *out=simulated;
    return simulated;
}
int __wrap_settimeofday(const struct timeval *,const struct timezone *);
int __wrap_settimeofday(const struct timeval *tv,const struct timezone *tz)
{
    assert(tv && !tz && tv->tv_usec==0);
    if (refuse) return -1;
    simulated=tv->tv_sec;
    ++writes;
    return 0;
}
int main(void)
{
    assert(setenv("TZ","UTC0",1)==0);
    tzset();
    assert(!medve_zoo_wall_clock_read().epoch);
    assert(medve_zoo_calendar_month_days(2028,2)==29 && medve_zoo_calendar_month_days(2027,2)==28);
    medve_zoo_calendar_t cal={.year=2026,.month=12,.day=8,.hour=21,.minute=59,.utc_offset_min=180};
    uint64_t epoch=0;
    assert(medve_zoo_calendar_to_epoch(&cal,&epoch) && epoch==UINT64_C(1796756340));
    simulated=(time_t)epoch;
    assert(medve_zoo_wall_clock_read().hour==18);
    refuse=true;
    assert(!medve_zoo_wall_clock_set(&cal) && writes==0);
    assert(medve_zoo_wall_clock_read().hour==18);
    refuse=false;
    assert(medve_zoo_wall_clock_set(&cal) && writes==1);
    medve_zoo_wall_clock_t now=medve_zoo_wall_clock_read();
    assert(!now.weekend && now.epoch==epoch && now.hour==21 && now.minute==59 && now.phase==MEDVE_ZOO_CLOCK_DAY);
    simulated+=60;
    now=medve_zoo_wall_clock_read();
    assert(now.hour==22 && !now.minute && now.phase==MEDVE_ZOO_CLOCK_NIGHT);
    simulated+=8*3600;
    now=medve_zoo_wall_clock_read();
    assert(now.hour==6 && now.phase==MEDVE_ZOO_CLOCK_DAY);
    medve_zoo_calendar_t out;
    assert(medve_zoo_wall_clock_get(&out) && out.day==9 && out.hour==6 && out.utc_offset_min==180);
    cal.month=2;cal.day=29;
    assert(!medve_zoo_wall_clock_set(&cal) && writes==1);
    cal.year=2028;
    assert(medve_zoo_wall_clock_set(&cal) && writes==2);
    cal.month=3;cal.day=4;
    assert(medve_zoo_wall_clock_set(&cal) && writes==3);
    assert(medve_zoo_wall_clock_read().weekend);
    cal.utc_offset_min=841;
    assert(!medve_zoo_wall_clock_set(&cal) && writes==3);
    simulated=1;
    assert(!medve_zoo_wall_clock_read().epoch && !medve_zoo_wall_clock_get(&out));
    puts("Zoo calendar: explicit set, invalid dates, UTC offset, true day/night and unknown boot passed");
}
