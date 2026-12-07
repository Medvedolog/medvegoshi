#include "zoo_lifecycle.h"

#include <math.h>

enum {
    DAY_MINUTES=1440, EGG_DAYS=1, JUVENILE_DAYS=3, ELDER_DAYS=5,
    EGG_FACTOR=DAY_MINUTES/10, WARM_MINUTES=48, OFFLINE_CARE_LIMIT=8*60
};
/* Explicit safety bound for a clock that has been unknown for a long time.
 * It is far above any lifetime; it cannot force departure or skip a phase. */
#define MAX_AGE_MINUTES 52560000.0

static bool adult_valid(unsigned days)
{
    return days>=MEDVE_ZOO_LIFE_ADULT_DAYS_MIN &&
           days<=MEDVE_ZOO_LIFE_ADULT_DAYS_MAX;
}

static double end_age(const medve_zoo_life_t *s)
{
    return (EGG_DAYS+JUVENILE_DAYS+s->adult_days+ELDER_DAYS)*DAY_MINUTES;
}

static bool valid(const medve_zoo_life_t *s)
{
    return s && adult_valid(s->adult_days) && isfinite(s->age_minutes) &&
           s->age_minutes>=0.0 && s->age_minutes<=MAX_AGE_MINUTES &&
           (!s->departed || s->age_minutes>=end_age(s));
}

static bool known_clock_code(medve_zoo_life_clock_t c)
{
    return c==MEDVE_ZOO_CLOCK_UNKNOWN || c==MEDVE_ZOO_CLOCK_DAY ||
           c==MEDVE_ZOO_CLOCK_NIGHT;
}

bool medve_zoo_life_init(medve_zoo_life_t *s, unsigned days)
{
    if (!s || !adult_valid(days)) return false;
    *s=(medve_zoo_life_t){.adult_days=days};
    return true;
}

medve_zoo_life_stage_t medve_zoo_life_stage(const medve_zoo_life_t *s)
{
    if (!valid(s)) return MEDVE_ZOO_LIFE_INVALID;
    if (s->departed) return MEDVE_ZOO_LIFE_STAR;
    /* Use the same division and comparisons as fase_vida(). */
    const double day=s->age_minutes/DAY_MINUTES;
    if (day<EGG_DAYS) return MEDVE_ZOO_LIFE_EGG;
    if (day<EGG_DAYS+JUVENILE_DAYS) return MEDVE_ZOO_LIFE_JUVENILE;
    if (day<EGG_DAYS+JUVENILE_DAYS+s->adult_days) return MEDVE_ZOO_LIFE_ADULT;
    return MEDVE_ZOO_LIFE_ELDER;
}

bool medve_zoo_life_clock_from_hour(double h, medve_zoo_life_clock_t *clock)
{
    if (!clock || !isfinite(h) || h<0.0 || h>=24.0) return false;
    *clock=h>=22.0 || h<6.0 ? MEDVE_ZOO_CLOCK_NIGHT : MEDVE_ZOO_CLOCK_DAY;
    return true;
}

bool medve_zoo_life_advance(medve_zoo_life_t *s,uint32_t elapsed,double scale,
                            medve_zoo_life_clock_t clock,medve_zoo_life_event_t *event)
{
    const medve_zoo_life_stage_t before=medve_zoo_life_stage(s);
    if (before==MEDVE_ZOO_LIFE_INVALID || !known_clock_code(clock) ||
        elapsed>MEDVE_ZOO_LIFE_MAX_STEP_MS || !isfinite(scale) || scale<1.0 ||
        scale>MEDVE_ZOO_LIFE_MAX_TIME_SCALE) return false;

    medve_zoo_life_event_t transition=MEDVE_ZOO_LIFE_EVENT_NONE;
    if (before==MEDVE_ZOO_LIFE_STAR) {
        if (clock==MEDVE_ZOO_CLOCK_DAY) transition=MEDVE_ZOO_LIFE_EVENT_REBIRTH_READY;
    } else {
        const double delta=elapsed/60000.0 *
                           (before==MEDVE_ZOO_LIFE_EGG ? EGG_FACTOR : scale);
        s->age_minutes=fmin(MAX_AGE_MINUTES,s->age_minutes+delta);
        if (before==MEDVE_ZOO_LIFE_ELDER && s->age_minutes>=end_age(s) &&
            clock==MEDVE_ZOO_CLOCK_NIGHT) {
            s->departed=true;
            transition=MEDVE_ZOO_LIFE_EVENT_DEPART;
        } else {
            const medve_zoo_life_stage_t stage=medve_zoo_life_stage(s);
            if (stage!=before) {
                if (stage==MEDVE_ZOO_LIFE_JUVENILE) transition=MEDVE_ZOO_LIFE_EVENT_HATCH;
                else if (stage==MEDVE_ZOO_LIFE_ADULT) transition=MEDVE_ZOO_LIFE_EVENT_GROW;
                else if (stage==MEDVE_ZOO_LIFE_ELDER) transition=MEDVE_ZOO_LIFE_EVENT_AGE;
            }
        }
    }
    if (event) *event=transition;
    return true;
}

bool medve_zoo_life_warm_egg(medve_zoo_life_t *s)
{
    if (medve_zoo_life_stage(s)!=MEDVE_ZOO_LIFE_EGG) return false;
    s->age_minutes+=WARM_MINUTES;
    return true;
}

bool medve_zoo_life_prepare_rebirth(const medve_zoo_life_t *current,
                                    medve_zoo_life_clock_t clock,bool confirmed,
                                    unsigned days,medve_zoo_life_t *candidate)
{
    const medve_zoo_life_stage_t stage=medve_zoo_life_stage(current);
    if (stage==MEDVE_ZOO_LIFE_INVALID || candidate==current || !known_clock_code(clock) ||
        (!confirmed && (stage!=MEDVE_ZOO_LIFE_STAR || clock!=MEDVE_ZOO_CLOCK_DAY)))
        return false;
    return medve_zoo_life_init(candidate,days);
}

bool medve_zoo_life_recover_offline(medve_zoo_life_t *s,uint64_t saved,uint64_t now,
                                    bool trusted,medve_zoo_life_offline_t *plan)
{
    const medve_zoo_life_stage_t stage=medve_zoo_life_stage(s);
    if (stage==MEDVE_ZOO_LIFE_INVALID || !plan) return false;
    medve_zoo_life_offline_t result={0};
    if (trusted && saved>0 && now>saved) {
        const uint64_t minutes=(now-saved)/60;
        result.recovery_due=true;
        result.care_minutes=minutes>OFFLINE_CARE_LIMIT ? OFFLINE_CARE_LIMIT :
                                                        (unsigned)minutes;
        if (stage==MEDVE_ZOO_LIFE_EGG) {
            s->age_minutes=fmin(s->age_minutes+(double)minutes*EGG_FACTOR,
                               EGG_DAYS*DAY_MINUTES);
        } else if (stage!=MEDVE_ZOO_LIFE_STAR) {
            s->age_minutes=fmin(s->age_minutes+(double)minutes,end_age(s)-1.0);
        }
    }
    *plan=result;
    return true;
}

