/* Parse a tiny test-only command stream, recording exact draw consumption. */
#include "vida_walk_sleep.h"

#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned consumed, size;
    struct { char type; double value; } values[12];
} draws_t;

static double consume(draws_t *d,char type)
{
    assert(d->consumed<d->size && d->values[d->consumed].type==type);
    return d->values[d->consumed++].value;
}

static double unit(void *d) { return consume(d,'r'); }
static unsigned choice(void *d) { return (unsigned)consume(d,'c'); }

static void get_draws(draws_t *d)
{
    assert(scanf("%u",&d->size)==1 && d->size<=12);
    for (unsigned i=0;i<d->size;++i)
        assert(scanf(" %c %lf",&d->values[i].type,&d->values[i].value)==2);
}

static int phrase(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s,"Пойду спать...")) return 0;
    assert(!strcmp(s,"Доброй ночи!"));
    return 1;
}

static void report(const medve_vida_state_t *s,const medve_vida_frame_t *f)
{
    printf("%d %d %d %d %.17g %.17g %" PRId64 " %" PRId64 " %.17g "
           "%.17g %.17g %d %d %u %d %.17g %.17g %.17g %d %d %d %" PRId64 " %d\n",
           s->move,s->last_move,s->asleep,s->going_sleep,s->x,s->next_idle_ms,
           s->awake_until_ms,s->move_at_ms,s->duration_ms,s->walk_from_x,
           s->walk_to_x,f->move,f->asleep,f->fields,f->flip,f->dy,f->sx,f->sy,
           f->eyes,f->mouth,f->tear,f->elapsed_ms,phrase(f->say));
}

static void reject_invalid(void)
{
    medve_vida_state_t s={0};
    medve_vida_frame_t f={.x=100};
    assert(!medve_vida_init(&s,0,NAN) && !s.ready);
    assert(!medve_vida_step(&s,100,false,NULL,&f) && f.x==100);
    assert(medve_vida_init(&s,20,110));
    assert(!medve_vida_walk_replay(&s,20,100,0) && !s.move);
    assert(!medve_vida_step(&s,19,false,NULL,&f) && s.last_ms==20);
    assert(!medve_vida_step(&s,20,true,NULL,&f) && !s.going_sleep);
    assert(medve_vida_walk_replay(&s,20,150,100));
    assert(!medve_vida_step(&s,120,false,NULL,&f));
    assert(s.move==MEDVE_VIDA_WALK && s.x==110 && f.x==100);
}

int main(void)
{
    reject_invalid();
    medve_vida_state_t s={0};
    char op;
    int64_t ms;
    while (scanf(" %c %" SCNd64,&op,&ms)==2) {
        medve_vida_frame_t f={0};
        draws_t d={0};
        medve_vida_random_t rng={.unit=unit,.sleep_choice=choice,.ctx=&d};
        double x,duration;
        int flag;
        switch (op) {
        case 'I':
            assert(scanf("%lf",&x)==1 && medve_vida_init(&s,ms,x));
            break;
        case 'R':
            assert(scanf("%lf %lf",&x,&duration)==2);
            assert(medve_vida_walk_replay(&s,ms,x,duration));
            break;
        case 'W':
            assert(scanf("%d",&flag)==1);
            get_draws(&d);
            assert(medve_vida_walk_start(&s,ms,flag,&rng));
            break;
        case 'A':
            assert(medve_vida_wake(&s,ms));
            break;
        case 'S':
            assert(scanf("%d",&flag)==1);
            get_draws(&d);
            assert(medve_vida_step(&s,ms,flag,&rng,&f));
            break;
        default: assert(false);
        }
        assert(d.consumed==d.size);
        report(&s,&f);
    }
    assert(feof(stdin));
    return 0;
}

