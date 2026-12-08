#include "vida_walk_sleep.h"

#include <math.h>
#include <string.h>

/* Keep integer millisecond stamps exact as doubles in fractional deadlines. */
#define MAX_NOW INT64_C(9007199254730000)
#define PI 3.14159265358979323846

static const char *const sleep_lines[] = {"Пойду спать...", "Доброй ночи!"};

static bool valid_x(double x)
{
    return isfinite(x) && x >= 0.0 && x <= 240.0;
}

static bool valid_time(const medve_vida_state_t *s, int64_t now)
{
    return s && s->ready && now >= 0 && now <= MAX_NOW && now >= s->last_ms;
}

static bool unit_draw(const medve_vida_random_t *rng, double *out)
{
    if (!rng || !rng->unit) return false;
    const double v = rng->unit(rng->ctx);
    if (!isfinite(v) || v < 0.0 || v >= 1.0) return false;
    *out = v;
    return true;
}

bool medve_vida_init(medve_vida_state_t *s, int64_t now, double x)
{
    if (!s || now < 0 || now > MAX_NOW || !valid_x(x)) return false;
    *s = (medve_vida_state_t){.x=x, .last_ms=now,
                              .next_idle_ms=(double)now+1500.0, .ready=true};
    return true;
}

static void walk(medve_vida_state_t *s, int64_t now, double target,
                 double duration)
{
    s->last_ms = s->move_at_ms = now;
    s->move = MEDVE_VIDA_WALK;
    s->walk_from_x = s->x;
    s->walk_to_x = target;
    s->duration_ms = duration;
}

bool medve_vida_walk_replay(medve_vida_state_t *s, int64_t now,
                           double target, double duration)
{
    if (!valid_time(s, now) || !valid_x(target) ||
        !isfinite(duration) || duration <= 0.0) return false;
    walk(s, now, target, duration);
    return true;
}

bool medve_vida_walk_start(medve_vida_state_t *s, int64_t now, bool slow,
                           const medve_vida_random_t *rng)
{
    if (!valid_time(s, now)) return false;
    double target=s->x;
    for (unsigned i=0; i<8 && fabs(target-s->x)<30.0; ++i) {
        double draw;
        if (!unit_draw(rng, &draw)) return false;
        target = 40.0 + draw*125.0;
    }
    const double duration = fmax(1400.0, fabs(target-s->x)*32.0) *
                            (slow ? 2.0 : 1.0);
    walk(s, now, target, duration);
    s->last_move = MEDVE_VIDA_WALK;
    return true;
}

bool medve_vida_place(medve_vida_state_t *s,int64_t now,double x)
{
    if(!valid_time(s,now) || !valid_x(x))return false;
    s->last_ms=now;
    s->x=x;
    s->move=MEDVE_VIDA_NONE;
    s->going_sleep=false;
    s->next_idle_ms=(double)now+1500;
    s->say=NULL;
    return true;
}

bool medve_vida_wake(medve_vida_state_t *s, int64_t now)
{
    if (!valid_time(s, now)) return false;
    s->last_ms = now;
    s->asleep = s->going_sleep = false;
    if (s->awake_until_ms < now+60000) s->awake_until_ms = now+60000;
    return true;
}

bool medve_vida_allow_sleep(medve_vida_state_t *s,int64_t now)
{
    if (!valid_time(s,now)) return false;
    s->last_ms=now;
    s->awake_until_ms=now-1;
    return true;
}

bool medve_vida_restore_sleep(medve_vida_state_t *s,int64_t now)
{
    if (!valid_time(s,now)) return false;
    s->last_ms=now;
    s->awake_until_ms=now-1;
    s->asleep=true;
    s->going_sleep=false;
    s->move=MEDVE_VIDA_NONE;
    s->say=NULL;
    return true;
}

static bool start_yawn(medve_vida_state_t *s, int64_t now,
                       const medve_vida_random_t *rng)
{
    if (!rng || !rng->sleep_choice || s->recent_count>8) return false;
    unsigned phrase=0;
    for (unsigned i=0;i<5;++i) {
        phrase = rng->sleep_choice(rng->ctx);
        if (phrase>=sizeof sleep_lines/sizeof sleep_lines[0]) return false;
        bool seen=false;
        for (unsigned j=0;j<s->recent_count;++j)
            if (s->recent_sleep[j]==phrase) { seen=true; break; }
        if (!seen) break;
    }
    if (s->recent_count==8) {
        memmove(s->recent_sleep,s->recent_sleep+1,7);
        s->recent_count=7;
    }
    s->recent_sleep[s->recent_count++]=(uint8_t)phrase;
    s->going_sleep=true;
    s->move=s->last_move=MEDVE_VIDA_YAWN;
    s->move_at_ms=now;
    s->duration_ms=3000.0;
    s->say=sleep_lines[phrase];
    s->say_at_ms=now;
    s->say_until_ms=now+5200;
    return true;
}

static void yawn_pose(medve_vida_frame_t *f, double u)
{
    f->fields |= MEDVE_VIDA_POSE_EYES | MEDVE_VIDA_POSE_MOUTH;
    if (u<0.15) {
        f->eyes=MEDVE_VIDA_EYES_SLEEPY;
        f->mouth=MEDVE_VIDA_MOUTH_O;
    } else if (u<0.75) {
        const double a=(u-0.15)/(0.75-0.15);
        const double bump=sin(PI*a);
        f->eyes=MEDVE_VIDA_EYES_CLOSED;
        f->mouth=MEDVE_VIDA_MOUTH_OPEN;
        f->fields |= MEDVE_VIDA_POSE_SX | MEDVE_VIDA_POSE_SY;
        f->sy=1.0+0.07*bump;
        f->sx=1.0-0.03*bump;
    } else {
        f->eyes=u<0.90 ? MEDVE_VIDA_EYES_SLEEPY : MEDVE_VIDA_EYES_NORMAL;
        f->mouth=MEDVE_VIDA_MOUTH_HALF;
        f->fields |= MEDVE_VIDA_POSE_FX;
        f->tear=u<0.92;
    }
}

bool medve_vida_step(medve_vida_state_t *s, int64_t now, bool sleep_due,
                     const medve_vida_random_t *rng, medve_vida_frame_t *frame)
{
    if (!frame || !valid_time(s, now)) return false;
    medve_vida_state_t next=*s;
    medve_vida_frame_t out={0};
    next.last_ms=now;
    if (sleep_due && now>next.awake_until_ms) {
        if (next.asleep || (next.move==MEDVE_VIDA_NONE && next.going_sleep)) {
            next.going_sleep=false;
            next.asleep=true;
            out.move=MEDVE_VIDA_SLEEP;
        } else if (next.move==MEDVE_VIDA_NONE &&
                   !start_yawn(&next,now,rng)) return false;
    } else {
        next.asleep=false;
        if (!sleep_due) next.going_sleep=false;
    }

    if (out.move!=MEDVE_VIDA_SLEEP && next.move!=MEDVE_VIDA_NONE) {
        if (next.move_at_ms<0 || next.move_at_ms>now ||
            !(next.duration_ms>0.0) || !isfinite(next.duration_ms)) return false;
        out.move=next.move;
        out.elapsed_ms=now-next.move_at_ms;
        out.fields=MEDVE_VIDA_POSE_MS;
        const double u=fmin(1.0,(double)out.elapsed_ms/next.duration_ms);
        if (next.move==MEDVE_VIDA_WALK) {
            const double ease=u*u*(3.0-2.0*u);
            next.x=next.walk_from_x+(next.walk_to_x-next.walk_from_x)*ease;
            out.fields |= MEDVE_VIDA_POSE_FLIP | MEDVE_VIDA_POSE_DY;
            out.flip=next.walk_to_x>next.walk_from_x ? 1 : -1;
            out.dy=u<1.0 ? -fabs(sin((double)out.elapsed_ms/140.0))*2.5 : 0.0;
        } else if (next.move==MEDVE_VIDA_YAWN) {
            yawn_pose(&out,u);
        } else {
            return false;
        }
        if (u>=1.0) {
            double draw;
            if (!unit_draw(rng,&draw)) return false;
            next.move=MEDVE_VIDA_NONE;
            next.next_idle_ms=(double)now + (1800.0 + draw*3000.0);
        }
    }

    if (next.say && now>=next.say_until_ms) next.say=NULL;
    if (next.say && !next.asleep && now-next.say_at_ms<3120 &&
        !(out.fields&MEDVE_VIDA_POSE_MOUTH)) {
        out.fields |= MEDVE_VIDA_POSE_MOUTH;
        out.mouth=(now/180)%2 ? MEDVE_VIDA_MOUTH_OPEN : MEDVE_VIDA_MOUTH_SMILE;
    }
    out.x=next.x;
    out.asleep=next.asleep;
    out.say=next.say;
    *s=next;
    *frame=out;
    return true;
}

