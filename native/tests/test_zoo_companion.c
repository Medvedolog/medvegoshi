#include "brain_store.h"
#include "snn_zoo_companion.h"
typedef struct {
    const char *id;
    uint32_t seed;
    const unsigned char *data;
    size_t size;
} zoo_birth_t;
#include "snn_zoo_births.inc"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *alloc(size_t n,void *ctx){(void)ctx;return malloc(n);}
static void drop(void *p,void *ctx){(void)ctx;free(p);}
static uint32_t random_state=UINT32_C(0xb6239382);
static uint32_t draw(void)
{
    uint32_t x=random_state;
    x^=x<<13; x^=x>>17; x^=x<<5;
    return random_state=x;
}
static uint8_t bits(void *ctx,unsigned n) {(void)ctx; return draw()&((1u<<n)-1);}
static int16_t noise(void *ctx,int32_t scale) {(void)ctx;return (int16_t)((int32_t)(draw()%(2*scale+1))-scale);}
static medve_snn_owner_t * birth(void)
{
    return medve_snn_owner_create(zoo_birth_cachorro,
                                 sizeof zoo_birth_cachorro,alloc,drop,NULL);
}
static uint8_t blob[MEDVE_BRAIN_WIRE_BYTES], loaded[MEDVE_BRAIN_WIRE_BYTES],
               scratch[MEDVE_BRAIN_WIRE_BYTES];
int main(int argc,char **argv)
{
    assert(argc==2);
    medve_snn_owner_t *owner=birth();
    assert(owner && medve_snn_owner_seed(owner)==53129);
    medve_snn_cerebro_t *brain=medve_snn_owner_cerebro(owner);
    medve_companion_t state;
    assert(medve_companion_init(&state,brain,1000));
    const medve_snn_random_t rng={.get_bits=bits,.get_noise=noise};
    medve_companion_cue_t cue;
    unsigned spontaneous=0, responses=0;
    for (unsigned i=2;i<=3600;++i) {
        const int64_t now=(int64_t)i*1000;
        if (i==1500) {
            assert(medve_companion_event(&state,MEDVE_EVENT_CARINHO,now-300));
            assert(!medve_companion_event(&state,MEDVE_EVENT_CARINHO,now-400));
        }
        if (i==1800) assert(medve_companion_event(&state,MEDVE_EVENT_COMIDA,now-200));
        assert(medve_companion_step(&state,now,-1,false,false,&rng,&cue));
        assert(state.allowed[cue.action]);
        if (cue.started && cue.motion!=MEDVE_COMP_NONE) {
            if (i<1500) ++spontaneous;
            else ++responses;
        }
    }
    assert(spontaneous && responses);
    assert(brain->net->tick && brain->age_seconds==3599);
    for(unsigned i=0;i<10;++i) assert(!brain->encoder->activation[i]&&!brain->encoder->burst[i]);
    for(unsigned i=28;i<61;++i) assert(!brain->encoder->activation[i]&&!brain->encoder->burst[i]);
    assert(brain->action_minute[brain->last_action]==UINT16_MAX);
    assert(medve_snn_owner_snapshot(owner,0,blob,sizeof blob)==sizeof blob);
    assert(medve_brain_store_save(argv[1],MEDVE_BRAIN_KARAMELKA,blob,sizeof blob,scratch,sizeof scratch));
    medve_snn_owner_destroy(owner);
    owner=birth();
    assert(medve_brain_store_load(argv[1],MEDVE_BRAIN_KARAMELKA,loaded,sizeof loaded,
                                 scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_PRIMARY);
    assert(!memcmp(blob,loaded,sizeof blob));
    assert(medve_snn_owner_restore(owner,loaded,sizeof loaded,true));
    memset(loaded,0,sizeof loaded);
    assert(medve_snn_owner_snapshot(owner,0,loaded,sizeof loaded)==sizeof loaded);
    assert(!memcmp(blob,loaded,sizeof blob));
    assert(medve_brain_store_load(argv[1],MEDVE_BRAIN_PIP,loaded,sizeof loaded,
                                 scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_EMPTY);
    assert(medve_brain_store_load(argv[1],MEDVE_BRAIN_RYSKA,loaded,sizeof loaded,
                                 scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_EMPTY);
    medve_snn_owner_destroy(owner);
    /* Each new owner starts empty, keeps its own learned snapshot, and
     * cannot restore a valid snapshot copied from a different resident. */
    medve_brain_pet_t invalid=MEDVE_BRAIN_PIP;
    assert(!medve_brain_pet_find("../cachorro",&invalid) && invalid==MEDVE_BRAIN_PIP);
    assert(!medve_brain_pet_name((medve_brain_pet_t)-1));
    for (size_t i=0;i<sizeof zoo_births/sizeof *zoo_births;++i) {
        const zoo_birth_t *b=&zoo_births[i];
        medve_brain_pet_t pet;
        assert(medve_brain_pet_find(b->id,&pet) && !strcmp(medve_brain_pet_name(pet),b->id));
        assert(pet!=MEDVE_BRAIN_PIP && pet!=MEDVE_BRAIN_RYSKA);
        owner=medve_snn_owner_create(b->data,b->size,alloc,drop,NULL);
        assert(owner && medve_snn_owner_seed(owner)==b->seed);
        if (pet!=MEDVE_BRAIN_KARAMELKA)
            assert(!medve_snn_owner_restore(owner,blob,sizeof blob,true));
        else {
            assert(medve_brain_store_load(argv[1],pet,loaded,sizeof loaded,
                                        scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_PRIMARY);
            assert(!memcmp(blob,loaded,sizeof blob));
            assert(medve_snn_owner_restore(owner,loaded,sizeof loaded,true));
            medve_snn_owner_destroy(owner);
            continue;
        }
        assert(medve_brain_store_load(argv[1],pet,loaded,sizeof loaded,
                                    scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_EMPTY);
        assert(medve_companion_init(&state,medve_snn_owner_cerebro(owner),1000));
        assert(medve_companion_event(&state,MEDVE_EVENT_CARINHO,1900));
        assert(medve_companion_step(&state,2000,-1,false,false,&rng,&cue));
        assert(medve_snn_owner_snapshot(owner,0,loaded,sizeof loaded)==sizeof loaded);
        assert(medve_brain_store_save(argv[1],pet,loaded,sizeof loaded,scratch,sizeof scratch));
        medve_snn_owner_destroy(owner);
    }
    for (size_t i=0;i<sizeof zoo_births/sizeof *zoo_births;++i) {
        const zoo_birth_t *b=&zoo_births[i];
        medve_brain_pet_t pet;
        medve_brain_view_t v;
        assert(medve_brain_pet_find(b->id,&pet));
        assert(medve_brain_store_load(argv[1],pet,loaded,sizeof loaded,
                                    scratch,sizeof scratch)==MEDVE_BRAIN_LOAD_PRIMARY);
        assert(medve_brain_decode(loaded,sizeof loaded,&v) && v.header.seed==b->seed);
        if (pet==MEDVE_BRAIN_KARAMELKA) assert(!memcmp(blob,loaded,sizeof blob));
        owner=medve_snn_owner_create(b->data,b->size,alloc,drop,NULL);
        assert(owner&&medve_snn_owner_restore(owner,loaded,sizeof loaded,true));
        medve_snn_owner_destroy(owner);
    }
    puts("Zoo roster: 12 independent birth seeds and learned snapshots; wrong-owner CAPB refused");
    printf("Zoo Companion: %u spontaneous cues, %u later cues over 3599 modeled seconds; CAPB reload exact and other pets untouched\n",spontaneous,responses);
    return 0;
}
