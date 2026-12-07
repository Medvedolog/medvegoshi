#include "zoo_care.h"

#include <math.h>

static bool stat_valid(double v)
{
    return isfinite(v) && v>=0.0 && v<=100.0;
}

static bool valid(const medve_zoo_care_t *s)
{
    return s && s->waste<=3 && stat_valid(s->satiety) &&
           stat_valid(s->happiness) && stat_valid(s->energy) && stat_valid(s->health);
}

static double limit(double v)
{
    return v<0.0 ? 0.0 : v>100.0 ? 100.0 : v;
}

void medve_zoo_care_init(medve_zoo_care_t *s)
{
    if (s) *s=(medve_zoo_care_t){.satiety=80, .happiness=80, .energy=80, .health=100};
}

medve_zoo_care_result_t medve_zoo_care_apply(medve_zoo_care_t *s,
                                           medve_zoo_care_action_t action,
                                           bool sleeping)
{
    if (!valid(s) || action<MEDVE_ZOO_CARE_FEED ||
        action>MEDVE_ZOO_CARE_BODY_TOUCH) return MEDVE_ZOO_CARE_INVALID;
    if (sleeping && action!=MEDVE_ZOO_CARE_BODY_TOUCH)
        return MEDVE_ZOO_CARE_SLEEPING;
    switch (action) {
    case MEDVE_ZOO_CARE_FEED:
        if (s->satiety>=99.5) return MEDVE_ZOO_CARE_FULL;
        s->satiety=limit(s->satiety+25.0);
        s->energy=limit(s->energy+6.0);
        break;
    case MEDVE_ZOO_CARE_AFFECTION:
        s->happiness=limit(s->happiness+20.0);
        break;
    case MEDVE_ZOO_CARE_BATH:
        s->waste=0;
        s->health=limit(s->health+10.0);
        s->energy=limit(s->energy+10.0);
        break;
    case MEDVE_ZOO_CARE_MEDICINE:
        if (!s->sick) return MEDVE_ZOO_CARE_NOT_SICK;
        s->sick=false;
        s->health=limit(s->health+35.0);
        break;
    case MEDVE_ZOO_CARE_BODY_TOUCH:
        s->happiness=limit(s->happiness+3.0);
        break;
    }
    return MEDVE_ZOO_CARE_APPLIED;
}

static bool draw(medve_zoo_care_random_fn random_unit, void *ctx, double *out)
{
    if (!random_unit) return false;
    const double v=random_unit(ctx);
    if (!isfinite(v) || v<0.0 || v>=1.0) return false;
    *out=v;
    return true;
}

bool medve_zoo_care_tick_minute(medve_zoo_care_t *s, bool night, bool offline,
                               medve_zoo_care_random_fn random_unit, void *ctx,
                               unsigned *events)
{
    if (!valid(s)) return false;
    medve_zoo_care_t next=*s;
    unsigned feedback=0;
    double v;
    if (next.asleep) {
        next.satiety-=0.1;
        next.energy+=1.2;
        const bool wakes=(!night && !next.nap) || (next.nap && next.energy>=60.0);
        if (wakes && !offline) {
            next.asleep=next.nap=false;
            feedback |= MEDVE_ZOO_CARE_EVENT_WAKE;
        }
    } else {
        next.satiety-=0.25;
        next.happiness-=0.2;
        next.energy-=0.15;
        if (next.waste<3) {
            if (!draw(random_unit,ctx,&v)) return false;
            if (v<0.012) ++next.waste;
        }
        if (night || next.energy<8.0) {
            next.asleep=true;
            next.nap=!night;
            if (!offline) feedback |= night ? MEDVE_ZOO_CARE_EVENT_SLEEP :
                                              MEDVE_ZOO_CARE_EVENT_NAP;
        }
    }
    if (!next.sick && (next.waste>=2 || next.satiety<15.0)) {
        if (!draw(random_unit,ctx,&v)) return false;
        if (v<0.015) {
            next.sick=true;
            if (!offline) feedback |= MEDVE_ZOO_CARE_EVENT_SICK;
        }
    }
    const double loss=next.waste*0.2 + (next.satiety<15.0 ? 0.6 : 0.0) +
                       (next.sick ? 0.6 : 0.0);
    next.health+=loss!=0.0 ? -loss : 0.3;
    if (offline && next.health<15.0) next.health=15.0;
    next.satiety=limit(next.satiety);
    next.happiness=limit(next.happiness);
    next.energy=limit(next.energy);
    next.health=limit(next.health);
    *s=next;
    if (events) *events=feedback;
    return true;
}

