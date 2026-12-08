#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "zoo_wall_clock.h"
#include <sys/time.h>
#include <time.h>

static bool manual_zone;
static int manual_offset;

bool medve_zoo_epoch_usable(uint64_t epoch)
{
    return epoch>=UINT64_C(1704067200) && epoch<UINT64_C(4102444800); /* 2024–2099 */
}

static bool leap(int y) { return y%4==0 && (y%100!=0 || y%400==0); }

unsigned medve_zoo_calendar_month_days(int year,int month)
{
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return month<1 || month>12 ? 0 : days[month-1]+(month==2 && leap(year));
}

bool medve_zoo_calendar_to_epoch(const medve_zoo_calendar_t *d,uint64_t *epoch)
{
    if (!d || !epoch || d->year<2024 || d->year>2099 || d->day<1 ||
        (unsigned)d->day>medve_zoo_calendar_month_days(d->year,d->month) ||
        d->hour<0 || d->hour>23 || d->minute<0 || d->minute>59 ||
        d->utc_offset_min < -720 || d->utc_offset_min > 840) return false;
    int days=0;
    for (int y=1970;y<d->year;++y) days+=leap(y)?366:365;
    for (int m=1;m<d->month;++m) days+=(int)medve_zoo_calendar_month_days(d->year,m);
    days+=d->day-1;
    const int64_t utc=(int64_t)days*86400+d->hour*3600+d->minute*60-d->utc_offset_min*60;
    if (utc<0 || !medve_zoo_epoch_usable((uint64_t)utc)) return false;
    *epoch=(uint64_t)utc;
    return true;
}

bool medve_zoo_wall_clock_set(const medve_zoo_calendar_t *date)
{
    uint64_t epoch;
    if (!medve_zoo_calendar_to_epoch(date,&epoch)) return false;
    const time_t t=(time_t)epoch;
    if (t<0 || (uint64_t)t!=epoch) return false;
    const struct timeval tv={.tv_sec=t,.tv_usec=0};
    if (settimeofday(&tv,NULL)!=0) return false;
    manual_offset=date->utc_offset_min;
    manual_zone=true;
    return true;
}

static bool read_parts(time_t *t,struct tm *tm)
{
    *t=time(NULL);
    if (*t<0 || !medve_zoo_epoch_usable((uint64_t)*t)) return false;
    if (manual_zone) {
        const int64_t local=(int64_t)*t+manual_offset*60;
        const time_t shifted=(time_t)local;
        return (int64_t)shifted==local && gmtime_r(&shifted,tm);
    }
    return localtime_r(t,tm)!=NULL;
}

bool medve_zoo_wall_clock_get(medve_zoo_calendar_t *date)
{
    struct tm tm;
    time_t t;
    if (!date || !read_parts(&t,&tm)) return false;
    medve_zoo_calendar_t d={.year=tm.tm_year+1900,.month=tm.tm_mon+1,
        .day=tm.tm_mday,.hour=tm.tm_hour,.minute=tm.tm_min,
        .utc_offset_min=manual_zone?manual_offset:0};
    if (!manual_zone) { /* Get the effective local offset without tm_gmtoff. */
        uint64_t raw;
        if (medve_zoo_calendar_to_epoch(&d,&raw)) {
            const int64_t k=((int64_t)raw-(int64_t)t+tm.tm_sec)/60;
            if (k>=-720 && k<=840) d.utc_offset_min=(int)k;
        }
    }
    *date=d;
    return true;
}

medve_zoo_wall_clock_t medve_zoo_wall_clock_read(void)
{
    medve_zoo_wall_clock_t clock={0};
    struct tm tm;
    time_t t;
    if (!read_parts(&t,&tm) || tm.tm_min<0 || tm.tm_min>59 ||
        !medve_zoo_life_clock_from_hour(tm.tm_hour,&clock.phase)) return clock;
    clock.epoch=(uint64_t)t;
    clock.hour=(unsigned)tm.tm_hour;
    clock.minute=(unsigned)tm.tm_min;
    clock.weekend=tm.tm_wday==0 || tm.tm_wday==6;
    return clock;
}
