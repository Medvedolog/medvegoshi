/* Source-faithful Pip UI action regression, including MGP1 sleep save.
 * Link the actual MIT Pip-KeyPet pet.c, not a mock.
 */
#include "pip_care_native.h"
#include "pip_face_tap.h"
#include "pip_save.h"
#include "moods.h"
#include "voice.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void rejected_inputs(void)
{
    pet_t pet={0};
    pet_init(&pet,INT64_C(1780000000),0,1234);
    medve_pip_care_result_t result={.mood=777,.voice=888,
                                     .changed=false,.asleep=false};
    const pet_t before=pet;
    const medve_pip_care_result_t original=result;
    assert(!medve_pip_care_apply(NULL,MEDVE_PIP_CARE_FEED,&result));
    assert(!medve_pip_care_apply(&pet,MEDVE_PIP_CARE_FEED,NULL));
    assert(!medve_pip_care_apply(&pet,(medve_pip_care_action_t)-1,&result));
    assert(!medve_pip_care_apply(&pet,(medve_pip_care_action_t)999,&result));
    assert(memcmp(&pet,&before,sizeof pet)==0);
    assert(memcmp(&result,&original,sizeof result)==0);
}

static void feeding_and_exhaustion(void)
{
    pet_t p={0};
    pet_init(&p,INT64_C(1780000000),0,0xC0FFEE);
    medve_pip_care_result_t r;
    /* 90% food: the original Pip reports he is already stuffed. */
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_FEED,&r));
    assert(r.mood==PIP_NAUSEOUS && r.voice==VOICE_BURP && r.changed);
    assert(p.food==1.0f);
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_FEED,&r));
    assert(r.mood==PIP_DISGUSTED && r.voice==VOICE_BURP);
    p.energy=0.05f;
    const float fun=p.fun, love=p.love, energy=p.energy;
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_PLAY,&r));
    assert(r.mood==PIP_NO && r.voice==VOICE_HMPH && !r.changed);
    assert(p.fun==fun && p.love==love && p.energy==energy);
    p.energy=0.8f;
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_PLAY,&r));
    assert(r.changed && r.mood==PIP_HAPPY && r.voice==VOICE_HAPPY);
    assert(p.fun>=fun && p.energy<0.8f);
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_STROKE,&r));
    assert(r.mood==PIP_LOVE && r.voice==VOICE_LOVE && r.changed);
    const float before_annoy=p.annoy;
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_POKE,&r));
    assert(r.mood==PIP_SURPRISED && r.voice==VOICE_POKE);
    assert(p.annoy>before_annoy);
}

static void bed_and_recovery(void)
{
    pet_t p={0};
    pet_init(&p,INT64_C(1780000000),0,0xA1B2C3);
    medve_pip_care_result_t r;
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_BED_TOGGLE,&r));
    assert(r.changed && r.asleep && p.bedded && r.mood==PIP_ASLEEP);
    assert(r.voice==VOICE_YAWN && pet_mood(&p,0)==PIP_ASLEEP);
    uint8_t bytes[PIP_SAVE_MAX_BYTES];
    size_t n=pip_save_encode(&p,bytes,sizeof bytes);
    assert(n>0 && n<=sizeof bytes);
    pet_t restored={0};
    assert(pip_save_decode(bytes,n,&restored));
    assert(restored.asleep && restored.bedded);
    pet_update(&restored,restored.last+3600,0);
    assert(restored.asleep && restored.bedded);
    assert(restored.energy>=p.energy);
    assert(medve_pip_care_apply(&restored,MEDVE_PIP_CARE_BED_TOGGLE,&r));
    assert(r.changed && !r.asleep && !restored.bedded);
    assert(restored.up_until==restored.last+600);
    assert(r.mood==PIP_SURPRISED && r.voice==VOICE_OH);
    n=pip_save_encode(&restored,bytes,sizeof bytes);
    assert(n>0);
    pet_t after={0};
    assert(pip_save_decode(bytes,n,&after));
    assert(!after.asleep && !after.bedded && after.up_until==restored.up_until);
    puts("Pip N2: sleep/wake survives versioned CRC save and source time update");
}

static void face_tap_gate(void)
{
    medve_pip_face_tap_t g={0};
    for (unsigned sleep=0;sleep<2;++sleep) {
        pet_t p={0};
        pet_init(&p,INT64_C(1780000000),0,1234);
        if (sleep) (void)pet_event(&p,PET_SLEEP);
        const float initial_love=p.love,initial_annoy=p.annoy;
        medve_pip_face_tap_begin(&g,1000000,100,100);
        medve_pip_face_tap_move(&g,1100000,102,102,220,176);
        assert(medve_pip_face_tap_release(&g,1150000));
        medve_pip_care_result_t r;
        assert(medve_pip_care_apply(&p,sleep?MEDVE_PIP_CARE_WAKE:MEDVE_PIP_CARE_POKE,&r));
        assert(!p.asleep && p.annoy==initial_annoy+1);
        assert(sleep ? p.love==initial_love : p.love<initial_love);
        assert(!medve_pip_face_tap_release(&g,1150001)); /* never dispatch twice */
    }
    medve_pip_face_tap_begin(&g,1000000,100,100);
    assert(!medve_pip_face_tap_release(&g,1700000)); /* stationary hold */
    medve_pip_face_tap_begin(&g,1000000,100,100);
    medve_pip_face_tap_move(&g,1050000,106,100,220,176);
    medve_pip_face_tap_move(&g,1100000,100,100,220,176);
    assert(!medve_pip_face_tap_release(&g,1150000)); /* traveled 25+, zero displacement */
    medve_pip_face_tap_begin(&g,1000000,100,100);
    medve_pip_face_tap_move(&g,1100000,100,110,220,176);
    assert(!medve_pip_face_tap_release(&g,1150000)); /* normalized vertical distance */
    medve_pip_face_tap_begin(&g,1000000,100,100);
    medve_pip_face_tap_cancel(&g);
    assert(!medve_pip_face_tap_release(&g,1150000)); /* press lost / changed page */
    medve_pip_face_tap_begin(&g,1000000,100,100);
    assert(medve_pip_face_tap_release(&g,1299999));
    medve_pip_face_tap_begin(&g,1000000,100,100);
    assert(!medve_pip_face_tap_release(&g,1300000));
    puts("Pip N2 tap gate: wake/poke, long hold, normalized cumulative drag, cancel, edge timing");
}

static void face_guided_stroke(void)
{
    medve_pip_face_tap_t g={0};
    float x=99,y=99;
    medve_pip_face_tap_begin(&g,0,110,88);
    assert(medve_pip_face_gaze(&g,220,176,&x,&y) && x==0 && y==0);
    medve_pip_face_tap_move(&g,100000,220,0,220,176);
    assert(medve_pip_face_gaze(&g,220,176,&x,&y) && x>1.45f && y< -1.45f);
    assert(!medve_pip_face_stroke_frame(&g,350000).recent);
    assert(!medve_pip_face_tap_release(&g,360000)); /* fast drag is neither tap nor stroke */
    assert(!medve_pip_face_gaze(&g,220,176,&x,&y));

    medve_pip_face_tap_begin(&g,0,110,88);
    for (int i=1;i<=9;++i) {
        medve_pip_face_tap_move(&g,i*50000,110+(i%2?40:0),88,220,176);
        assert(!medve_pip_face_stroke_frame(&g,i*50000).recent);
    }
    assert(medve_pip_face_gaze(&g,220,176,&x,&y)); /* exact 450ms is too soon */
    medve_pip_face_tap_move(&g,450001,110,88,220,176);
    medve_pip_face_stroke_t f=medve_pip_face_stroke_frame(&g,450001);
    assert(f.recent && !f.stroke && !f.love);
    assert(!medve_pip_face_gaze(&g,220,176,&x,&y));
    pet_t p={0};
    pet_init(&p,INT64_C(1780000000),0,1234);
    p.love=p.fun=0.25f;
    unsigned strokes=0;
    for (int i=1;i<=51;++i) {
        const int64_t now=450001+i*50000;
        medve_pip_face_tap_move(&g,now,i%2?150:110,88,220,176);
        f=medve_pip_face_stroke_frame(&g,now);
        assert(f.recent);
        assert(f.stroke==(i%11==0)); /* 500ms alone is not enough */
        assert(f.love==(i>50));
        if (f.stroke) { (void)pet_event(&p,PET_STROKE);++strokes; }
    }
    assert(strokes==4 && fabsf(p.love-0.45f)<0.00001f && fabsf(p.fun-0.29f)<0.00001f);
    assert(!medve_pip_face_stroke_frame(&g,3300001).recent); /* last motion expired */
    assert(!medve_pip_face_tap_release(&g,3300001));

    medve_pip_face_tap_begin(&g,0,0,0);
    medve_pip_face_tap_move(&g,460000,40,0,220,176);
    f=medve_pip_face_stroke_frame(&g,460000);
    assert(f.recent && !f.stroke);
    medve_pip_face_tap_move(&g,1000000,60,0,220,176);
    assert(!medve_pip_face_stroke_frame(&g,1000000).stroke); /* no catch-up on late LVGL tick */
    medve_pip_face_tap_cancel(&g);
    assert(!medve_pip_face_stroke_frame(&g,1000001).recent);
    puts("Pip N2: bounded gaze, slow rub, earned strokes, affection tier and cancel");
}

static void sleeping_face_wake(void)
{
    const int moods[]={PIP_SURPRISED,PIP_ANNOYED,PIP_INDIGNANT};
    for (unsigned i=0;i<sizeof moods/sizeof moods[0];++i) {
        pet_t p={0};
        pet_init(&p,INT64_C(1780000000),0,1234);
        p.energy=i==1 ? 0.3f : 0.8f;
        (void)pet_event(&p,PET_SLEEP);
        /* Recent repeated wake is grumpy independently of current energy. */
        if (i==2) p.woke_at=p.last-5;
        const float love=p.love,annoy=p.annoy;
        pet_t ref=p;
        assert(pet_event(&ref,PET_WAKE)==moods[i]);
        medve_pip_care_result_t r;
        assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_WAKE,&r));
        assert(r.changed && !r.asleep && !p.bedded && !p.asleep);
        assert(r.mood==moods[i] && r.voice==(i ? VOICE_GROWL : VOICE_OH));
        assert(p.love==love && p.annoy==annoy+1 && p.up_until==p.last+600);
        assert(p.woke_at==ref.woke_at && p.up_until==ref.up_until);
        /* Calling the one-way wake adapter on an awake Pip cannot poke or sleep. */
        assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_WAKE,&r));
        assert(!r.changed && !r.asleep && r.mood==-1 && r.voice==-1 && !p.bedded);
        assert(p.love==love && p.annoy==annoy+1);
    }
    puts("Pip N2 sleeping face: one source wake, three moods, no poke");
}

static void maze_finish_after_clock_catchup(void)
{
    const int64_t day=INT64_C(86400);
    pet_t p={0};
    pet_init(&p,day+22*3600+59*60+55,0,1234);
    p.energy=0.4f;
    assert(!p.asleep && p.energy>=pet_tune.play_tired);

    /* A maze can outlast the first 60-second step spanning 23:00.
     * Snapshot AFTER catch-up: natural time drift is not a reward. */
    pet_update(&p,p.last+70,0);
    assert(p.asleep && p.energy>=pet_tune.play_tired);
    unsigned char before[sizeof p];
    memcpy(before,&p,sizeof p);
    medve_pip_care_result_t r;
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_PLAY,&r));
    assert(!r.changed && r.asleep && r.mood==PIP_ASLEEP && r.voice==-1);
    assert(memcmp(before,&p,sizeof p)==0);

    /* A second valid launch can run out of energy while staying awake. */
    pet_init(&p,day+12*3600,0,1234);
    p.energy=pet_tune.play_tired+0.001f;
    pet_update(&p,p.last+70,0);
    assert(!p.asleep && p.energy<pet_tune.play_tired);
    memcpy(before,&p,sizeof p);
    assert(medve_pip_care_apply(&p,MEDVE_PIP_CARE_PLAY,&r));
    assert(!r.changed && !r.asleep && r.mood==PIP_NO);
    assert(memcmp(before,&p,sizeof p)==0);
}

int main(void)
{
    rejected_inputs();
    feeding_and_exhaustion();
    bed_and_recovery();
    maze_finish_after_clock_catchup();
    sleeping_face_wake();
    face_tap_gate();
    face_guided_stroke();
    puts("Pip N2 source care: overfed, refused play, stroke, poke and bedtime OK");
    return 0;
}
