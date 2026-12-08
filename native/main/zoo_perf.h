/* Bench-only timing helpers. These count software events, not LCD scanouts. */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MEDVE_ZOO_PERF_OFF,
    MEDVE_ZOO_PERF_CARE,
    MEDVE_ZOO_PERF_COMPANION,
    MEDVE_ZOO_PERF_EXPLORE
} medve_zoo_perf_mode_t;

enum { MEDVE_ZOO_PERF_BINS=11, MEDVE_ZOO_PERF_WINDOW_US=10000000 };
static const uint32_t medve_perf_bounds[MEDVE_ZOO_PERF_BINS]={
    250,500,1000,2000,4000,8000,16000,25000,40000,80000,UINT32_MAX
};

typedef struct {
    uint32_t n,max_us,hist[MEDVE_ZOO_PERF_BINS];
    uint64_t total_us;
} medve_perf_time_t;

typedef struct {
    medve_zoo_perf_mode_t mode;
    int64_t began;
    medve_perf_time_t paint,panel,touch;
    uint64_t panel_bytes;
    uint32_t panel_errors,touch_errors;
} medve_zoo_perf_t;

static inline bool medve_perf_record(medve_perf_time_t *time,int64_t begin,int64_t end)
{
    if(begin<0 || end<begin)return false;
    const uint64_t d=(uint64_t)(end-begin);
    const uint32_t us=d>UINT32_MAX?UINT32_MAX:(uint32_t)d;
    unsigned i=0;
    while(us>medve_perf_bounds[i])++i;
    ++time->hist[i];++time->n;
    if(us>time->max_us)time->max_us=us;
    time->total_us+=us;
    return true;
}

/* Return the ceiling of the nearest-rank histogram bucket, not an exact quantile. */
static inline uint32_t medve_perf_quantile_bound(const medve_perf_time_t *t,unsigned p)
{
    if(!t->n || p<1 || p>100)return 0;
    const uint64_t rank=((uint64_t)t->n*p+99)/100;
    uint64_t found=0;
    for(unsigned i=0;i<MEDVE_ZOO_PERF_BINS;++i){
        found+=t->hist[i];
        if(found>=rank)return medve_perf_bounds[i]<t->max_us?medve_perf_bounds[i]:t->max_us;
    }
    return 0;
}

static inline bool medve_perf_segment(medve_zoo_perf_t *s,medve_zoo_perf_mode_t mode,int64_t now)
{
    if(mode==MEDVE_ZOO_PERF_OFF && s->mode==MEDVE_ZOO_PERF_OFF)return false;
    if(now<0 || mode==MEDVE_ZOO_PERF_OFF || s->mode!=mode || now<s->began)
        *s=(medve_zoo_perf_t){.mode=now<0?MEDVE_ZOO_PERF_OFF:mode,.began=now};
    return s->mode!=MEDVE_ZOO_PERF_OFF;
}

#if CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH
/* Single LVGL owner; implemented by Zoo controller and UI driver respectively. */
medve_zoo_perf_mode_t medve_zoo_game_perf_mode(void);
void medve_zoo_perf_painted(int64_t begin);
#endif
