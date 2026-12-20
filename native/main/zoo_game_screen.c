/* Native Zoo, independent from the dedicated Pip and Ryska profiles.
 * Original rasterized art, source care math and first Vida movements.
 * No MicroPython save import; real calendar is optional. */
#include "zoo_game_screen.h"
#include "game_scene.h"
#include "game_drawer.h"
#include "vida_walk_sleep.h"
#include "vida_companion_motion.h"
#include "zoo_art.h"
#include "zoo_care.h"
#include "zoo_explore.h"
#include "zoo_sfx.h"
#include "zoo_nvs.h"
#include "native_storage.h"
#include "zoo_wall_clock.h"
#include "zoo_companion_service.h"
#include "zoo_companion_touch.h"
#include "zoo_carry.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#if CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH
#include "zoo_perf.h"
#endif
#include <stdio.h>
#include <string.h>

#include "touch_layout.h"
enum { W = 240, H = 116, FEET = 104, DEFAULT_X = 120 };
typedef enum { ACT_FEED, ACT_AFFECTION, ACT_BATH, ACT_MEDICINE,
               ACT_WALK, ACT_BED, ACT_TOUCH, ACT_BACK, ACT_CLOCK, ACT_MODE, ACT_EXPLORE, ACT_BRAIN_DIAG, ACT_COUNT } action_t;

typedef struct {
    medve_zoo_care_t care;
    medve_vida_state_t vida;
    medve_zoo_life_t life;
    medve_explore_t roam;
    double saved_age;
    uint32_t rng;
    int64_t next_minute, last_saved, action_due, retry_after, last_tick, closed_at;
    uint64_t saved_epoch;
    bool closed;
    medve_zoo_save_status_t loaded;
    bool initialized, manual_sleep, dirty, failed;
} resident_t;

static resident_t residents[MEDVE_ZOO_PET_COUNT];
static resident_t *active;
static const medve_zoo_pet_t *actor;
static lv_obj_t *page, *return_page, *canvas, *title, *message, *stats, *bed_label, *clock_label, *mode_label;
static lv_obj_t *controls[ACT_COUNT];
static medve_zoo_life_clock_t zoo_clock;
static medve_zoo_wall_clock_t wall;
static int64_t wall_checked=-1000;
static void refresh_clock(int64_t now)
{
    if (now-wall_checked<1000) return;
    wall=medve_zoo_wall_clock_read();
    if (wall.epoch) zoo_clock=MEDVE_ZOO_CLOCK_UNKNOWN;
    wall_checked=now;
}
static medve_zoo_life_clock_t life_clock(void)
{
    return wall.epoch ? wall.phase : zoo_clock;
}
static uint16_t *pixels;
static medve_zoo_art_pose_t reaction;
static int64_t reaction_until;
static const char *feedback;
static char stats_shown[120];
static bool bed_shown, companion_sleep, companion_warning;
static int64_t companion_idle_after;
static char companion_speech[96];
static int stage_shown;
static bool mode_shown;
static lv_obj_t *walk_label, *roam_label;
static bool roaming, surprise_hidden;
static int64_t surprise_retry;
static lv_obj_t *brain_panel, *brain_text;
static bool brain_open;
static int64_t brain_diag_at=-1;
static medve_zoo_companion_result_t brain_diag;
static medve_game_drawer_t zoo_drawer;
static bool zoo_scene_override;
static medve_zoo_teach_contact_t teach_contact;
static medve_zoo_carry_t carry;
static bool teach_suppress_click,teach_owns_press_lock;
static medve_explore_input_t roam_touch;
static void leave_roam(int64_t now);
static int old_x, old_y, old_pose, old_scene, old_stage;
static bool old_cracked, old_approach_breath;
static bool old_flip;
static unsigned old_sx=1000,old_sy=1000;
static medve_vida_cue_t companion_motion=MEDVE_VIDA_CUE_COUNT;
static int64_t companion_motion_at, old_confetti_at=-1, old_notes_at=-1, old_frost_at=-1, old_dirt_at=-1;
static bool old_hole,old_submerged;
static int old_sparkle_phase=-1, old_frost_phase=-1;
static medve_zoo_art_pose_t companion_motion_face;
static action_t action_args[ACT_COUNT] = {
    ACT_FEED, ACT_AFFECTION, ACT_BATH, ACT_MEDICINE,
    ACT_WALK, ACT_BED, ACT_TOUCH, ACT_BACK, ACT_CLOCK, ACT_MODE, ACT_EXPLORE, ACT_BRAIN_DIAG,
};

static uint32_t draw(void *ctx)
{
    resident_t *r=ctx;
    uint32_t x=r->rng;
    x^=x<<13; x^=x>>17; x^=x<<5;
    return r->rng=x;
}
static double unit(void *ctx) { return (double)draw(ctx)/4294967296.0; }
static unsigned phrase(void *ctx) { return draw(ctx)&1u; }
static medve_vida_random_t vida_rng(void)
{
    return (medve_vida_random_t){.unit=unit,.sleep_choice=phrase,.ctx=active};
}
static int64_t uptime_ms(void) { return esp_timer_get_time()/1000; }
static bool sleeping(void)
{
    return companion_sleep || active->manual_sleep || active->care.asleep || active->care.nap;
}
static medve_zoo_life_stage_t visible_stage(void)
{
    return surprise_hidden ? MEDVE_ZOO_LIFE_EGG : medve_zoo_life_stage(&active->life);
}
static void say(const char *text, medve_zoo_art_pose_t pose, int64_t until)
{
    feedback=text; reaction=pose; reaction_until=until;
}
static medve_scene_phase_t zoo_scene(bool star)
{
    if(star)return MEDVE_SCENE_NIGHT;
    if(zoo_scene_override)return medve_scene_current();
    const medve_zoo_life_clock_t clock=life_clock();
    return clock==MEDVE_ZOO_CLOCK_NIGHT?MEDVE_SCENE_NIGHT:
           clock==MEDVE_ZOO_CLOCK_DAY?MEDVE_SCENE_DAY:medve_scene_current();
}
static medve_scene_phase_t zoo_drawer_scene_at(void *context)
{
    (void)context;
    return zoo_scene(false);
}
static void update_zoo_drawer_scene(medve_zoo_life_stage_t stage)
{
    if(!zoo_drawer.scene_name)return;
    const char *name=medve_scene_name(zoo_scene(stage==MEDVE_ZOO_LIFE_STAR));
    char text[64];
    snprintf(text,sizeof text,"Сцена: %s",name?name:"?");
    if(strcmp(lv_label_get_text(zoo_drawer.scene_name),text))
        lv_label_set_text(zoo_drawer.scene_name,text);
}
#if CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH
medve_zoo_perf_mode_t medve_zoo_game_perf_mode(void)
{
    if(!active || lv_screen_active()!=page || medve_game_drawer_busy(&zoo_drawer))
        return MEDVE_ZOO_PERF_OFF;
    return roaming?MEDVE_ZOO_PERF_EXPLORE:
           medve_zoo_companion_active()?MEDVE_ZOO_PERF_COMPANION:MEDVE_ZOO_PERF_CARE;
}
#define BENCH_PAINT_START() const int64_t paint_start=esp_timer_get_time()
#define BENCH_PAINT_END() medve_zoo_perf_painted(paint_start)
#else
#define BENCH_PAINT_START() ((void)0)
#define BENCH_PAINT_END() ((void)0)
#endif
static void paint(const medve_vida_frame_t *frame, int64_t now)
{
    medve_zoo_art_pose_t pose=MEDVE_ZOO_ART_IDLE;
    if (frame->asleep) pose=MEDVE_ZOO_ART_ASLEEP;
    else if (frame->move==MEDVE_VIDA_YAWN)
        pose=frame->eyes==MEDVE_VIDA_EYES_NORMAL ?
             MEDVE_ZOO_ART_EAT : MEDVE_ZOO_ART_ASLEEP;
    else if (now<reaction_until) pose=reaction;
    else if (active->care.sick) pose=MEDVE_ZOO_ART_SICK;
    else if (active->care.happiness<30 || active->care.satiety<25) pose=MEDVE_ZOO_ART_SAD;
    else if (now%4400<160) pose=MEDVE_ZOO_ART_BLINK;
    const medve_zoo_life_stage_t stage=visible_stage();
    const bool stationary=stage==MEDVE_ZOO_LIFE_EGG || stage==MEDVE_ZOO_LIFE_STAR;
    const bool cracked=stage==MEDVE_ZOO_LIFE_EGG && active->life.age_minutes>=720;
    bool flip=!stationary &&(frame->fields&MEDVE_VIDA_POSE_FLIP) && frame->flip<0;
    int x=(int)(frame->x+0.5), y=FEET+(int)frame->dy;
    unsigned sx=1000,sy=1000;
    medve_vida_cue_pose_t m;
    int64_t confetti_at=-1, notes_at=-1, frost_at=-1;
    int sparkle_phase=-1, frost_phase=-1;
    bool breath=false,hole=false,submerged=false;
    int64_t dirt_at=-1;
    const int64_t elapsed=now-companion_motion_at;
    medve_carry_pose_t carry_pose;
    const bool carry_visible=!stationary && medve_carry_pose(&carry,now,FEET,&carry_pose);
    if (carry_visible) {
        x=(int)(carry_pose.x+0.5);y=FEET+(int)carry_pose.dy;
        sx=(unsigned)(carry_pose.sx*1000+0.5);sy=(unsigned)(carry_pose.sy*1000+0.5);
        pose=carry_pose.fright?MEDVE_ZOO_ART_SURPRISED:MEDVE_ZOO_ART_IDLE;
        flip=carry_pose.flip;
        if(carry_pose.speak)say("Как высоко!",MEDVE_ZOO_ART_SURPRISED,now+1800);
    } else if (!stationary && !frame->asleep && !active->manual_sleep && !companion_sleep &&
        medve_vida_cue_pose(companion_motion,elapsed,&m)) {
        if (companion_motion==MEDVE_VIDA_CUE_PARTY && elapsed<MEDVE_VIDA_CONFETTI_END_MS) confetti_at=elapsed;
        if (companion_motion==MEDVE_VIDA_CUE_DANCE &&
            elapsed<medve_vida_cue_duration(MEDVE_VIDA_CUE_DANCE)) notes_at=elapsed;
        if (companion_motion==MEDVE_VIDA_CUE_SPIN && elapsed>=MEDVE_VIDA_SPARKLE_START_MS)
            sparkle_phase=(int)((now/120)%2);
        if (companion_motion==MEDVE_VIDA_CUE_TREMBLE && elapsed<MEDVE_VIDA_COLD_END_MS) {
            frost_at=elapsed;
            frost_phase=(int)((now/150)%2);
        }
        x+=(int)(m.dx>=0?m.dx+0.5:m.dx-0.5);
        y+=(int)(m.dy>=0?m.dy+0.5:m.dy-0.5);
        sx=(unsigned)(m.sx*1000+0.5);sy=(unsigned)(m.sy*1000+0.5);
        flip=m.flip;
        /* olhar has a round mouth only while turning; these sprites combine
         * eyes and mouth, so use the existing open-mouth pose in that phase. */
        if (companion_motion==MEDVE_VIDA_CUE_HIDE) {
            hole=m.hole;
            submerged=m.hide>0;
            if(m.dirt)dirt_at=elapsed;
            pose=elapsed<552?MEDVE_ZOO_ART_BLINK:
                 elapsed>=3450?MEDVE_ZOO_ART_HAPPY:MEDVE_ZOO_ART_IDLE;
            int top;double half;
            if(submerged&&medve_zoo_art_effect_anchor(actor->id,stage,pose,1000,1000,&top,&half))
                y+=(int)(-top*m.hide+0.5);
        } else if (companion_motion==MEDVE_VIDA_CUE_LOOK) {
            if (m.dx!=0) pose=MEDVE_ZOO_ART_SURPRISED;
        } else if (companion_motion==MEDVE_VIDA_CUE_STARTLE) {
            if (elapsed<MEDVE_VIDA_STARTLE_FACE_END_MS) pose=MEDVE_ZOO_ART_SURPRISED;
        } else if (companion_motion==MEDVE_VIDA_CUE_APPROACH) {
            if (elapsed>960 && elapsed<MEDVE_VIDA_APPROACH_BREATH_END_MS)
                pose=elapsed>1024 && elapsed<1600?MEDVE_ZOO_ART_EAT:MEDVE_ZOO_ART_HAPPY;
            breath=elapsed>=MEDVE_VIDA_APPROACH_BREATH_BEGIN_MS &&
                elapsed<MEDVE_VIDA_APPROACH_BREATH_END_MS;
        } else if (now>=reaction_until) pose=companion_motion_face;
    }
    if (stationary) { x=DEFAULT_X; y=FEET; }
    if (!carry_visible) {
        if (x<44) x=44;
        if (x>W-45) x=W-45;
    }
    const medve_scene_phase_t scene=zoo_scene(stage==MEDVE_ZOO_LIFE_STAR);
    if (x==old_x && y==old_y && (int)pose==old_pose &&
        old_flip==flip && old_scene==(int)scene && old_stage==(int)stage && old_cracked==cracked &&
        old_sx==sx && old_sy==sy && old_confetti_at==confetti_at &&
        old_sparkle_phase==sparkle_phase && old_notes_at==notes_at &&
        old_frost_at==frost_at && old_frost_phase==frost_phase && old_approach_breath==breath &&
        old_hole==hole && old_submerged==submerged && old_dirt_at==dirt_at) return;
    BENCH_PAINT_START();
    if (!medve_scene_render(pixels,W,H,scene,0)) return;
    if(hole)(void)medve_vida_hide_hole(pixels,W,H,x,FEET);
    /* Clip the descending sprite against the existing ground; never allocate
       a second canvas or overwrite scenery to fake the mask. */
    if (!medve_zoo_art_blit_scaled(pixels,W,submerged?FEET+2:H,actor->id,stage,pose,cracked,x,y,flip,sx,sy)) return;
    int top_offset;
    double half;
    if ((confetti_at>=0 || sparkle_phase>=0 || notes_at>=0) &&
        medve_zoo_art_effect_anchor(actor->id,stage,pose,sx,sy,&top_offset,&half)) {
        if (confetti_at>=0) (void)medve_vida_party_confetti(pixels,W,H,x,y+top_offset,confetti_at);
        if (sparkle_phase>=0) (void)medve_vida_spin_sparkles(pixels,W,H,x,y+top_offset,half,now,elapsed);
        if (notes_at>=0) (void)medve_vida_dance_notes(pixels,W,H,x,y+top_offset,half,notes_at);
    }
    if (frost_at>=0 || breath) {
        /* Only Karamelka can get this cue. Use her procedural head centre
         * and half width, scaled for the juvenile sprite and tremble pose. */
        const double scale=0.74*(stage==MEDVE_ZOO_LIFE_JUVENILE?0.62:1.0);
        const double head=y-76*scale*sy/1000.0;
        if (frost_at>=0)
            (void)medve_vida_tremble_frost(pixels,W,H,x,head,38*scale*sx/1000.0,now,frost_at);
        if (breath) (void)medve_vida_approach_breath(pixels,W,H,x,head,elapsed);
    }
    if(dirt_at>=0)(void)medve_vida_hide_dirt(pixels,W,H,x,FEET,dirt_at);
    old_hole=hole;old_submerged=submerged;old_dirt_at=dirt_at;
    old_approach_breath=breath;
    old_frost_at=frost_at;
    old_frost_phase=frost_phase;
    old_confetti_at=confetti_at;
    old_sparkle_phase=sparkle_phase;
    old_notes_at=notes_at;
    old_x=x; old_y=y; old_pose=pose;old_sx=sx;old_sy=sy; old_flip=flip; old_scene=(int)scene;
    old_stage=stage; old_cracked=cracked;
    lv_obj_invalidate(canvas);
    BENCH_PAINT_END();
}
static bool writable(void)
{
    return active->loaded==MEDVE_ZOO_SAVE_EMPTY || active->loaded==MEDVE_ZOO_SAVE_VALID;
}
static void checkpoint(int64_t now,bool force)
{
    if (!writable() || (!active->dirty && (!force || active->saved_age==active->life.age_minutes))) return;
    if (!force && (now<active->retry_after ||
        !((active->action_due && now>=active->action_due) ||
            now-active->last_saved>=300000))) return;
    const uint64_t epoch=surprise_hidden?0:wall.epoch;
    if (medve_zoo_nvs_save(actor->id,&active->care,&active->life,epoch)) {
        active->loaded=MEDVE_ZOO_SAVE_VALID;
        active->dirty=active->failed=false;
        active->last_saved=now;
        active->saved_age=active->life.age_minutes;
        active->saved_epoch=epoch;
        active->action_due=active->retry_after=0;
    } else {
        active->failed=true;
        active->retry_after=now+10000;
    }
}
static void action_changed(int64_t now)
{
    active->dirty=true;
    if (!active->action_due) active->action_due=now+15000;
}
static bool care_stage(medve_zoo_life_stage_t stage)
{
    return stage==MEDVE_ZOO_LIFE_JUVENILE || stage==MEDVE_ZOO_LIFE_ADULT ||
           stage==MEDVE_ZOO_LIFE_ELDER;
}
static unsigned adult_days(resident_t *r)
{
    return MEDVE_ZOO_LIFE_ADULT_DAYS_MIN + draw(r) %
        (MEDVE_ZOO_LIFE_ADULT_DAYS_MAX-MEDVE_ZOO_LIFE_ADULT_DAYS_MIN+1);
}
static void stage_changed(medve_zoo_life_stage_t stage,int64_t now)
{
    action_changed(now);
    /* A stage transition is durable when storage is ready, not just a pose. */
    active->action_due=now;
    if (stage==MEDVE_ZOO_LIFE_JUVENILE) {
        active->next_minute=now+60000;
        (void)medve_vida_init(&active->vida,now,DEFAULT_X);
        say("Я вылупился!",MEDVE_ZOO_ART_HAPPY,now+2000);
    } else if (stage==MEDVE_ZOO_LIFE_ADULT)
        say("Я вырос!",MEDVE_ZOO_ART_HAPPY,now+2000);
    else if (stage==MEDVE_ZOO_LIFE_ELDER)
        say("Я старенький!",MEDVE_ZOO_ART_IDLE,now+2000);
    else if (stage==MEDVE_ZOO_LIFE_STAR)
        say("Питомец стал звездой",MEDVE_ZOO_ART_IDLE,now+2000);
}

static void rebirth(int64_t now)
{
    if (now<active->retry_after || active->loaded==MEDVE_ZOO_SAVE_INVALID) return;
    const uint32_t prior_rng=active->rng;
    medve_zoo_life_t candidate;
    medve_zoo_care_t care;
    if (!medve_zoo_life_prepare_rebirth(&active->life,life_clock(),false,adult_days(active),&candidate)) return;
    medve_zoo_care_init(&care);
    if (writable() && !medve_zoo_nvs_save(actor->id,&care,&candidate,wall.epoch)) {
        active->rng=prior_rng;
        active->failed=true;
        active->retry_after=now+10000;
        return;
    }
    if (writable()) active->loaded=MEDVE_ZOO_SAVE_VALID;
    active->care=care;
    active->life=candidate;
    active->manual_sleep=active->failed=active->dirty=false;
    active->last_saved=now;
    active->saved_age=0;
    active->saved_epoch=wall.epoch;
    active->action_due=active->retry_after=0;
    active->next_minute=now+60000;
    (void)medve_vida_init(&active->vida,now,DEFAULT_X);
    say("Новое яйцо!",MEDVE_ZOO_ART_IDLE,now+2000);
}
static bool companion_allowed(void)
{
    return !surprise_hidden && actor && !actor->playable && writable() &&
           care_stage(medve_zoo_life_stage(&active->life)) &&
           medve_zoo_companion_available(actor->id);
}
static void release_teach_lock(void)
{
    if(canvas && teach_owns_press_lock)lv_obj_remove_flag(canvas,LV_OBJ_FLAG_PRESS_LOCK);
    teach_owns_press_lock=false;
}
static void cancel_teach_contact(void)
{
    medve_zoo_teach_cancel(&teach_contact);
    medve_carry_cancel(&carry);
    release_teach_lock();
}
static void brain_panel_show(bool show)
{
    brain_open=show;
    if (show) lv_obj_remove_flag(brain_panel,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(brain_panel,LV_OBJ_FLAG_HIDDEN);
}
static void brain_panel_render(int64_t now)
{
    if (!brain_open) return;
    char line[320];
    if (brain_diag_at<0 || now<brain_diag_at || now-brain_diag_at>3000) {
        snprintf(line,sizeof line,"Жду данные...");
    } else {
        const int16_t *d=brain_diag.drives;
        char clock[24];
        int minute=brain_diag.local_minute;
        if (minute>=0 && minute<1440)
            snprintf(clock,sizeof clock,"%02d:%02d",minute/60,minute%60);
        else snprintf(clock,sizeof clock,"не задано");
        snprintf(line,sizeof line,
            "Действие: %s\n%s   Время: %s\n\n"
            "Голод %d   Энергия %d\nНастроение %d\nСкука %d\nПривязанность %d\n"
            "Любопытство %d\nТревога %d%s",
            brain_diag.cue.label_ru,brain_diag.brain_sleeping?"Спит":"Бодрствует",clock,
            d[MEDVE_DRIVE_HUNGER]/10,d[MEDVE_DRIVE_ENERGY]/10,d[MEDVE_DRIVE_MOOD]/10,
            d[MEDVE_DRIVE_BOREDOM]/10,d[MEDVE_DRIVE_AFFECTION]/10,
            d[MEDVE_DRIVE_CURIOSITY]/10,d[MEDVE_DRIVE_STRESS]/10,
            brain_diag.checkpoint_warning?"\nОбучение не сохранено":"");
    }
    if (strcmp(lv_label_get_text(brain_text),line)) lv_label_set_text(brain_text,line);
}
static void companion_stop(void)
{
    cancel_teach_contact();
    medve_zoo_companion_stop();
    brain_diag_at=-1;
    if (brain_panel) brain_panel_show(false);
    if (controls[ACT_BRAIN_DIAG]) lv_obj_add_flag(controls[ACT_BRAIN_DIAG],LV_OBJ_FLAG_HIDDEN);
    companion_sleep=false;
    companion_motion=MEDVE_VIDA_CUE_COUNT;
}
static const char *companion_plain_speech(const char *line)
{
    if (!line || strlen(line)>=sizeof companion_speech) return NULL;
    strcpy(companion_speech,line);
    for (char *p=companion_speech;*p;++p) if (*p=='|') *p=' ';
    return companion_speech;
}
static void companion_update(int64_t now)
{
    if (!companion_allowed() && medve_zoo_companion_active()) companion_stop();
    const int local_minute=wall.epoch ? (int)(60*wall.hour+wall.minute) : -1;
    /* main.py's Cerebro senses use 18:00–06:00, independently of
     * Zoo's 22:00 bedtime and the brain's reward quiet hours. */
    const bool brain_night=local_minute>=0 ? (wall.hour<6 || wall.hour>=18) :
                                           life_clock()==MEDVE_ZOO_CLOCK_NIGHT;
    medve_zoo_companion_tick(now,local_minute,wall.epoch && wall.weekend,brain_night);
    medve_zoo_companion_result_t r;
    if (!medve_zoo_companion_take(&r)) return;
    companion_warning=r.checkpoint_warning;
    if (!r.ok) {
        companion_stop();
        say("Мозг недоступен",MEDVE_ZOO_ART_SAD,now+2400);
        return;
    }
    if (!medve_zoo_companion_active() || r.timestamp>now ||
        now-r.timestamp>1800 || !companion_allowed()) return;
    if (r.diagnostics_valid && r.cue.label_ru) {
        brain_diag=r;
        brain_diag_at=r.timestamp;
    }
    if (carry.phase!=MEDVE_CARRY_IDLE) return;
    /* Source main.py::ocioso_cerebro, separate from the brain's own
       RNG: quiet decisions permit occasional idle walk/look. */
    if (companion_motion!=MEDVE_VIDA_CUE_COUNT &&
        now-companion_motion_at>medve_vida_cue_duration(companion_motion))
        companion_motion=MEDVE_VIDA_CUE_COUNT;
    if (companion_motion==MEDVE_VIDA_CUE_HIDE) return;
    if (r.cue.action==MEDVE_SNN_ACTION_QUIET && companion_motion==MEDVE_VIDA_CUE_COUNT &&
        now>=companion_idle_after &&
        now>=reaction_until && !sleeping() && active->vida.move==MEDVE_VIDA_NONE) {
        companion_idle_after=now+2000;
        const double chance=unit(active);
        if (chance<0.35) {
            medve_vida_random_t rng=vida_rng();
            (void)medve_vida_walk_start(&active->vida,now,
                medve_zoo_life_stage(&active->life)==MEDVE_ZOO_LIFE_ELDER,&rng);
        } else if (chance<0.5) {
            companion_motion=MEDVE_VIDA_CUE_LOOK;
            companion_motion_at=now;
            return; /* No competing pose or speech for the quiet decision. */
        }
    }
    if (!r.cue.started) return;
    medve_zoo_art_pose_t pose=MEDVE_ZOO_ART_IDLE;
    medve_vida_cue_t move=MEDVE_VIDA_CUE_COUNT;
    switch (r.cue.motion) {
    case MEDVE_COMP_SLEEP:
        companion_sleep=true;
        companion_motion=MEDVE_VIDA_CUE_COUNT;
        (void)medve_vida_allow_sleep(&active->vida,now);
        break;
    case MEDVE_COMP_WAKE:
        companion_sleep=false;
        if (!sleeping()) (void)medve_vida_wake(&active->vida,now);
        break;
    case MEDVE_COMP_WALK: {
        medve_vida_random_t rng=vida_rng();
        if (!sleeping() && now>=reaction_until)
            (void)medve_vida_walk_start(&active->vida,now,
                medve_zoo_life_stage(&active->life)==MEDVE_ZOO_LIFE_ELDER,&rng);
        break;
    }
    case MEDVE_COMP_HAPPY: pose=MEDVE_ZOO_ART_HAPPY; break;
    case MEDVE_COMP_SAD: pose=MEDVE_ZOO_ART_SAD; break;
    case MEDVE_COMP_LOOK: pose=MEDVE_ZOO_ART_SURPRISED; break;
    case MEDVE_COMP_SCAN: move=MEDVE_VIDA_CUE_LOOK;break;
    case MEDVE_COMP_STARTLE: move=MEDVE_VIDA_CUE_STARTLE;break;
    case MEDVE_COMP_APPROACH: move=MEDVE_VIDA_CUE_APPROACH;break;
    case MEDVE_COMP_EAT: pose=MEDVE_ZOO_ART_EAT; break;
    case MEDVE_COMP_JUMP: move=MEDVE_VIDA_CUE_JUMP;pose=MEDVE_ZOO_ART_HAPPY;break;
    case MEDVE_COMP_DANCE: move=MEDVE_VIDA_CUE_DANCE;pose=MEDVE_ZOO_ART_HAPPY;break;
    case MEDVE_COMP_SPIN: move=MEDVE_VIDA_CUE_SPIN;pose=MEDVE_ZOO_ART_HAPPY;break;
    case MEDVE_COMP_PARTY: move=MEDVE_VIDA_CUE_PARTY;pose=MEDVE_ZOO_ART_HAPPY;break;
    case MEDVE_COMP_TREMBLE: move=MEDVE_VIDA_CUE_TREMBLE;pose=MEDVE_ZOO_ART_SURPRISED;break;
    case MEDVE_COMP_LAUGH: move=MEDVE_VIDA_CUE_LAUGH;pose=MEDVE_ZOO_ART_HAPPY;break;
    default: break;
    }
    /* Preserve manual reaction priority; the brain does not edit care stats. */
    if (!sleeping() && now>=reaction_until) {
        companion_motion=move;
        if (move!=MEDVE_VIDA_CUE_COUNT) {
            companion_motion_at=now;
            companion_motion_face=pose;
        }
        if (r.cue.speech || pose!=MEDVE_ZOO_ART_IDLE)
            say(companion_plain_speech(r.cue.speech),pose,now+1800);
    }
}

static unsigned roam_gap(void *ctx)
{
    return 50+draw(ctx)%61;
}
static void leave_roam(int64_t now)
{
    roaming=false;
    roam_touch=(medve_explore_input_t){0};
    active->roam.automatic=0;
    active->roam.last_tap=active->roam.jump_at=-1;
    active->roam.taps[0]=active->roam.taps[1]=0;
    active->next_minute=now+60000;
    old_pose=stage_shown=-1;
    stats_shown[0]='\0';
    for (unsigned i=ACT_FEED;i<=ACT_BED;++i)
        lv_obj_remove_flag(controls[i],LV_OBJ_FLAG_HIDDEN);
    if (mode_shown) lv_obj_remove_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(roam_label,"Гуляшки");
}
static void update_clock_label(void)
{
    char clock_text[16];
    const char *clock=zoo_clock==MEDVE_ZOO_CLOCK_UNKNOWN ? "Время" :
        zoo_clock==MEDVE_ZOO_CLOCK_DAY ? "День" : "Ночь";
    if (wall.epoch) {
        snprintf(clock_text,sizeof clock_text,"%02u:%02u",wall.hour,wall.minute);
        clock=clock_text;
    }
    if (strcmp(lv_label_get_text(clock_label),clock)) lv_label_set_text(clock_label,clock);
}
static void paint_roam(int64_t now,medve_zoo_life_stage_t stage)
{
    roam_touch.awake=!sleeping();
    unsigned events;
    if (!medve_explore_step(&active->roam,now,&roam_touch,roam_gap,active,&events)) return;
    if (events) (void)medve_audio_zoo_enqueue(events);
    medve_explore_t *r=&active->roam;
    const medve_scene_phase_t phase=zoo_scene(false);
    BENCH_PAINT_START();
    if (!medve_scene_explore(pixels,W,H,phase,(uint32_t)now,(uint32_t)r->offset)) return;
    for (unsigned i=0;i<r->count;++i) {
        const int x=r->world[i]-r->offset,y=78+(int)((now/120+i)%4);
        if (x<-4 || x>W+4) continue;
        for (int dy=-4;dy<=4;++dy) for (int dx=-4;dx<=4;++dx)
            if (x+dx>=0 && x+dx<W && dx*dx+dy*dy<=16)
                pixels[(y+dy)*W+x+dx]=dx*dx+dy*dy>9?0xdc40:0xfe65;
    }
    const int feet=FEET+medve_explore_feet_delta(r,now,roam_touch.awake);
    const medve_zoo_art_pose_t pose=roam_touch.awake?MEDVE_ZOO_ART_HAPPY:MEDVE_ZOO_ART_ASLEEP;
    if (!medve_zoo_art_blit_stage(pixels,W,H,actor->id,stage,pose,false,110,feet,r->direction<0)) return;
    for (int j=0;j<7;++j) for (int y=57-j;y<=57+j;++y) {
        pixels[y*W+7+j]=r->automatic<0?0xfd40:0xffff;
        pixels[y*W+W-8-j]=r->automatic>0?0xfd40:0xffff;
    }
    lv_obj_invalidate(canvas);
    BENCH_PAINT_END();
    update_clock_label();
    char text[96];
    snprintf(text,sizeof text,"Поле %ld   Монеты %ld",(long)r->offset/(W*4)+1,(long)r->coins);
    if (strcmp(lv_label_get_text(message),text)) lv_label_set_text(message,text);
    const char *help=r->automatic ? "Три касания: остановиться" :
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        "Край: идти · Тап: прыжок\nТри касания: автоход";
#else
        "Держи край: идти\nКасание: прыжок\nТри касания: автоход";
#endif
    if (strcmp(lv_label_get_text(stats),help)) lv_label_set_text(stats,help);
}
static void roam_contact(lv_event_t *event)
{
    if (!roaming || !active || lv_screen_active()!=page || medve_game_drawer_busy(&zoo_drawer)) return;
    const lv_event_code_t code=lv_event_get_code(event);
    const int64_t now=uptime_ms();
    if (code==LV_EVENT_PRESS_LOST) { roam_touch.held=false;return; }
    lv_indev_t *indev=lv_indev_active();
    if (!indev) { roam_touch.held=false;return; }
    lv_area_t region;
    lv_point_t point;
    lv_obj_get_coords(canvas,&region);
    lv_indev_get_point(indev,&point);
    const int x=point.x-region.x1;
    if (code==LV_EVENT_RELEASED) {
        if (roam_touch.held && now-roam_touch.pressed_at<200 &&
            x>=0 && x<W && !sleeping()) (void)medve_explore_tap(&active->roam,now,x);
        roam_touch.held=false;
    } else if (x>=0 && x<W) {
        if (code==LV_EVENT_PRESSED) {
            roam_touch.held=true;
            roam_touch.pressed_at=now;
        }
        roam_touch.x=x;
    }
}
static void update_labels(const medve_vida_frame_t *frame, int64_t now)
{
    char buf[120];
    const medve_zoo_life_stage_t stage=visible_stage();
    const bool care=care_stage(stage);
    static const char *const stages[]={"", "Яйцо", "Малыш", "Взрослый", "Пожилой", "Звезда"};
    if (care) snprintf(buf,sizeof(buf),"Сытость %d   Радость %d\nЭнергия %d   Здоровье %d",
             (int)active->care.satiety,(int)active->care.happiness,
             (int)active->care.energy,(int)active->care.health);
    else snprintf(buf,sizeof(buf),"%s",stage==MEDVE_ZOO_LIFE_EGG ?
                  "Коснись яйца, чтобы согреть" : "Новое яйцо появится днём");
    if (stage_shown!=(int)stage) {
        for (unsigned i=ACT_FEED;i<=ACT_BED;++i) {
            if (care) lv_obj_remove_state(controls[i],LV_STATE_DISABLED);
            else lv_obj_add_state(controls[i],LV_STATE_DISABLED);
        }
        if (care) lv_obj_remove_state(controls[ACT_EXPLORE],LV_STATE_DISABLED);
        else lv_obj_add_state(controls[ACT_EXPLORE],LV_STATE_DISABLED);
        stage_shown=stage;
    }
    if (strcmp(stats_shown,buf)!=0) {
        strcpy(stats_shown,buf);
        lv_label_set_text(stats,buf);
    }
    const char *save_status=active->loaded==MEDVE_ZOO_SAVE_INVALID ? "Ошибка данных" :
        !writable() ? "Без сохранений" : active->failed ? "Ошибка записи" :
        active->dirty ? "Не сохранено" :
        active->loaded==MEDVE_ZOO_SAVE_VALID ? "Сохранено" : "Новый питомец";
    char normal[120];
    snprintf(normal,sizeof normal,"%s: %s",stages[stage],
             medve_zoo_companion_save_fault(actor->id) ? "Обучение не сохранено" :
             companion_warning ? "Проверь память" : medve_zoo_companion_active() ? "Режим «Сам»" : save_status);
    const char *line=surprise_hidden && medve_zoo_life_stage(&active->life)!=MEDVE_ZOO_LIFE_EGG ?
        "Сохраняю вылупление..." : care && frame->say ? frame->say :
        (now<reaction_until && feedback ? feedback : normal);
    const char *shown=lv_label_get_text(message);
    if (strcmp(shown,line)!=0) lv_label_set_text(message,line);
    update_clock_label();
    const bool show_mode=companion_allowed();
    if (show_mode!=mode_shown) {
        mode_shown=show_mode;
        if (show_mode) lv_obj_remove_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
#if !CONFIG_MEDVE_NATIVE_AMOLED_V2
        lv_obj_set_size(controls[ACT_WALK],show_mode?44:62,29);
        lv_obj_set_size(controls[ACT_BED],show_mode?53:66,29);
        lv_obj_set_width(walk_label,show_mode?40:58);
        lv_obj_set_width(bed_label,show_mode?49:62);
        lv_obj_set_pos(controls[ACT_EXPLORE],show_mode?52:71,283);
        lv_obj_set_pos(controls[ACT_MODE],137,283);
        lv_obj_set_pos(controls[ACT_BED],show_mode?182:169,283);
        lv_obj_center(walk_label); lv_obj_center(bed_label);
#endif
    }
    if (show_mode) {
        const char *mode=medve_zoo_companion_active() ? "Стоп" : "Сам";
        if (strcmp(lv_label_get_text(mode_label),mode)) lv_label_set_text(mode_label,mode);
    }
    const bool sleepy=sleeping();
    if (sleepy!=bed_shown) {
        bed_shown=sleepy;
        lv_label_set_text(bed_label,sleepy?"Будить":"Спать");
    }
}
static void tick(lv_timer_t *timer)
{
    (void)timer;
    medve_zoo_companion_idle();
    if (!active || lv_screen_active()!=page) return;
    const int64_t now=uptime_ms();
    refresh_clock(now);
    const int64_t delta=now-active->last_tick;
    active->last_tick=now;
    medve_zoo_life_event_t event=MEDVE_ZOO_LIFE_EVENT_NONE;
    if (delta>=0 && (!surprise_hidden ||
                     medve_zoo_life_stage(&active->life)==MEDVE_ZOO_LIFE_EGG)) {
        const uint32_t elapsed=delta>MEDVE_ZOO_LIFE_MAX_STEP_MS ?
            MEDVE_ZOO_LIFE_MAX_STEP_MS : (uint32_t)delta;
        (void)medve_zoo_life_advance(&active->life,elapsed,1.0,life_clock(),&event);
    }
    const medve_zoo_life_stage_t real_stage=medve_zoo_life_stage(&active->life);
    if (surprise_hidden && event!=MEDVE_ZOO_LIFE_EVENT_NONE &&
        real_stage==MEDVE_ZOO_LIFE_JUVENILE) {
        stage_changed(real_stage,now);
        event=MEDVE_ZOO_LIFE_EVENT_NONE;
    }
    if (surprise_hidden && real_stage==MEDVE_ZOO_LIFE_JUVENILE && now>=surprise_retry) {
        /* Publish the normal save first, then clear the reservation. A cut
         * between those writes resumes the same hatch, never a new draw. */
        checkpoint(now,false);
        if (!active->dirty && active->loaded==MEDVE_ZOO_SAVE_VALID &&
            medve_zoo_surprise_finish(actor->id)) {
            surprise_hidden=false;
            lv_label_set_text(title,actor->name_ru);
            say("Я вылупился!",MEDVE_ZOO_ART_HAPPY,now+2000);
        } else surprise_retry=now+1000;
    }
    const medve_zoo_life_stage_t stage=visible_stage();
    if (event==MEDVE_ZOO_LIFE_EVENT_REBIRTH_READY) rebirth(now);
    else if (event!=MEDVE_ZOO_LIFE_EVENT_NONE) stage_changed(stage,now);
    if (now-active->last_saved>=300000 && active->life.age_minutes!=active->saved_age)
        active->dirty=true;
    if (roaming && !care_stage(stage)) leave_roam(now);
    if (!roaming && care_stage(stage) && now>=active->next_minute) {
        /* Normal minute ticks, bounded after an active UI stall. */
        const unsigned cap=2;
        for (unsigned i=0; i<cap && now>=active->next_minute; ++i) {
            unsigned events=0;
            if (medve_zoo_care_tick_minute(&active->care,active->manual_sleep || (wall.epoch && wall.phase==MEDVE_ZOO_CLOCK_NIGHT),false,
                                           unit,active,&events)) active->dirty=true;
            active->next_minute+=60000;
            if (events&MEDVE_ZOO_CARE_EVENT_SICK)
                say("Питомец приболел",MEDVE_ZOO_ART_SICK,now+2000);
        }
        if (now>=active->next_minute) active->next_minute=now+60000;
    }
    checkpoint(now,false);
    if (medve_game_drawer_busy(&zoo_drawer)) {
        cancel_teach_contact();
        roam_touch.held=false;
        if(roaming) {
            active->roam.last_step=now;
            active->roam.last_tap=active->roam.jump_at=-1;
            active->roam.taps[0]=active->roam.taps[1]=0;
        }
        update_zoo_drawer_scene(stage);
        return;
    }
    if (roaming) {
        paint_roam(now,stage);
        return;
    }
    medve_carry_advance(&carry,now);
    companion_update(now);
    if (medve_zoo_companion_active()) lv_obj_remove_flag(controls[ACT_BRAIN_DIAG],LV_OBJ_FLAG_HIDDEN);
    brain_panel_render(now);
    medve_vida_frame_t frame;
    medve_vida_random_t rng=vida_rng();
    if (care_stage(visible_stage())) {
        if (!medve_vida_step(&active->vida,now,sleeping(),&rng,&frame)) return;
    } else frame=(medve_vida_frame_t){.x=DEFAULT_X};
    paint(&frame,now);
    update_labels(&frame,now);
}

static void teach_wake(int64_t now)
{
    if(!sleeping())return;
    companion_sleep=false;
    active->manual_sleep=false;
    active->care.asleep=active->care.nap=false;
    (void)medve_vida_wake(&active->vida,now);
    action_changed(now);
}
static void teach_canvas(lv_event_t *event)
{
    const lv_event_code_t code=lv_event_get_code(event);
    if(code==LV_EVENT_PRESS_LOST || surprise_hidden || !active || lv_screen_active()!=page || roaming || brain_open ||
       medve_game_drawer_busy(&zoo_drawer)) {
        cancel_teach_contact();
        return;
    }
    const bool teach=medve_zoo_companion_active() && companion_allowed();
    if(code==LV_EVENT_PRESSED)teach_suppress_click=teach;
    if(!care_stage(medve_zoo_life_stage(&active->life))) {
        cancel_teach_contact();
        return;
    }
    lv_indev_t *indev=lv_indev_active();
    if(!indev) {
        cancel_teach_contact();
        return;
    }
    lv_area_t region;
    lv_point_t pt;
    lv_obj_get_coords(canvas,&region);
    lv_indev_get_point(indev,&pt);
    const int16_t x=pt.x-region.x1,y=pt.y-region.y1;
    const int64_t now=uptime_ms();
    if(code==LV_EVENT_PRESSED) {
        const bool body=(!old_submerged || y<FEET+2) && medve_zoo_art_hit_scaled(actor->id,medve_zoo_life_stage(&active->life),
            (medve_zoo_art_pose_t)old_pose,old_x,old_y,old_flip,x,y,old_sx,old_sy);
        if(medve_zoo_teach_press(&teach_contact,x,y,now,body) && body &&
           !lv_obj_has_flag(canvas,LV_OBJ_FLAG_PRESS_LOCK)) {
            lv_obj_add_flag(canvas,LV_OBJ_FLAG_PRESS_LOCK);
            teach_owns_press_lock=true;
        }
    } else if(code==LV_EVENT_PRESSING) {
        medve_zoo_teach_move(&teach_contact,x,y);
        if(teach_contact.down && teach_contact.body && teach_contact.moved &&
           carry.phase!=MEDVE_CARRY_HELD) {
            if(medve_carry_begin(&carry,now,old_x,old_y,teach_contact.x,teach_contact.y)) {
                (void)medve_vida_place(&active->vida,now,old_x);
                teach_wake(now);
                companion_motion=MEDVE_VIDA_CUE_COUNT;
                teach_suppress_click=true; /* dragged body must not enter legacy CLICKED */
                if(teach)(void)medve_zoo_companion_carry(now);
            }
        }
        medve_carry_drag(&carry,now,x,y);
    } else if(code==LV_EVENT_RELEASED) {
        release_teach_lock();
        if(carry.phase==MEDVE_CARRY_HELD) {
            medve_carry_drag(&carry,now,x,y);
            int placed;
            if(medve_carry_release(&carry,now,FEET,&placed)) {
                (void)medve_vida_place(&active->vida,now,placed);
                say("Уф!",MEDVE_ZOO_ART_SURPRISED,now+1600);
            }
            medve_zoo_teach_cancel(&teach_contact);
            return;
        }
        if(!teach) {
            medve_zoo_teach_cancel(&teach_contact);
            return; /* Keep ordinary tap under the existing care button path. */
        }
        switch(medve_zoo_teach_release(&teach_contact,x,y,now)) {
        case MEDVE_ZOO_TEACH_AFFECTION:
            if(!medve_zoo_companion_event(MEDVE_EVENT_CARINHO,now))break;
            teach_wake(now);
            if(medve_zoo_care_apply(&active->care,MEDVE_ZOO_CARE_BODY_TOUCH,false)==MEDVE_ZOO_CARE_APPLIED)
                action_changed(now);
            companion_motion=MEDVE_VIDA_CUE_COUNT;
            say("Спасибо!",MEDVE_ZOO_ART_HAPPY,now+1700);
            break;
        case MEDVE_ZOO_TEACH_TOUCH:
            if(!medve_zoo_companion_event(MEDVE_EVENT_TOQUE,now))break;
            teach_wake(now);
            if(active->vida.move==MEDVE_VIDA_NONE) {
                companion_motion=MEDVE_VIDA_CUE_LOOK;
                companion_motion_at=now;
            }
            break;
        case MEDVE_ZOO_TEACH_PRAISE:
            if(!medve_zoo_companion_event(MEDVE_EVENT_ESTRELA,now))break;
            teach_wake(now);
            companion_motion=MEDVE_VIDA_CUE_PARTY;
            companion_motion_at=now;
            companion_motion_face=MEDVE_ZOO_ART_HAPPY;
            say("Звёздочка! Ура!",MEDVE_ZOO_ART_HAPPY,now+1700);
            break;
        case MEDVE_ZOO_TEACH_QUIET:
            if(!medve_zoo_companion_event(MEDVE_EVENT_SHH,now))break;
            if(!sleeping())(void)medve_vida_place(&active->vida,now,active->vida.x);
            companion_motion=MEDVE_VIDA_CUE_HIDE;
            companion_motion_at=now;
            say("Ладно… тс-с",MEDVE_ZOO_ART_BLINK,now+1700);
            break;
        default: break;
        }
    }
}

static void close_zoo_resident(void *context)
{
    (void)context;
    if(!active)return;
    tick(NULL); /* Settle age and care before the checkpoint. */
    const int64_t now=uptime_ms();
    if(roaming)leave_roam(now);
    companion_stop();
    checkpoint(now,true);
    active->closed_at=now;
    active->closed=true;
    active=NULL;
}
static void zoo_drawer_scene_changed(void *context)
{
    (void)context;
    zoo_scene_override=true;
}
static void clicked(lv_event_t *event)
{
    if (!active || lv_screen_active()!=page || medve_game_drawer_busy(&zoo_drawer)) return;
    const action_t *arg=lv_event_get_user_data(event);
    if (!arg) return;
    if (*arg==ACT_BRAIN_DIAG) {
        if (medve_zoo_companion_active()) {
            cancel_teach_contact();
            brain_panel_show(!brain_open);
            brain_panel_render(uptime_ms());
        }
        return;
    }
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    if (brain_open && *arg==ACT_BACK) {
        brain_panel_show(false);
        return;
    }
#endif
    if (brain_open && *arg!=ACT_BACK) return;
    if (surprise_hidden && *arg!=ACT_BACK && *arg!=ACT_TOUCH) return;
    if (surprise_hidden && *arg==ACT_TOUCH &&
        medve_zoo_life_stage(&active->life)!=MEDVE_ZOO_LIFE_EGG) return;
    if (*arg==ACT_TOUCH && (teach_suppress_click || medve_zoo_companion_active())) return;
    if (*arg==ACT_BACK && roaming) {
        leave_roam(uptime_ms());
        tick(NULL);
        return;
    }
    if (*arg==ACT_BACK) {
        close_zoo_resident(NULL);
        medve_game_drawer_reset(&zoo_drawer);
        if (return_page) lv_screen_load(return_page);
        return;
    }
    tick(NULL); /* Settle time under the pre-click clock and lifecycle. */
    const int64_t now=uptime_ms();
    if (*arg==ACT_EXPLORE) {
        if (roaming) leave_roam(now);
        else if (care_stage(medve_zoo_life_stage(&active->life))) {
            companion_stop();
            roaming=true;
            roam_touch=(medve_explore_input_t){0};
            active->roam.last=active->roam.last_step=now;
            for (unsigned i=ACT_FEED;i<=ACT_BED;++i)
                lv_obj_add_flag(controls[i],LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(roam_label,"К зверю");
        }
        tick(NULL);
        return;
    }
    if (roaming) return;
    if (*arg==ACT_MODE) {
        cancel_teach_contact();
        if (medve_zoo_companion_active()) {
            companion_stop();
            if (!sleeping()) (void)medve_vida_wake(&active->vida,now);
            say("Забота",MEDVE_ZOO_ART_IDLE,now+1000);
        } else if (companion_allowed() && sleeping()) {
            say("Сначала разбуди меня",MEDVE_ZOO_ART_ASLEEP,now+1800);
        } else if (companion_allowed()) {
            companion_idle_after=now+2000;
            companion_warning=false;
            if (medve_zoo_companion_start(actor->id))
                say("Теперь мой ход!",MEDVE_ZOO_ART_HAPPY,now+1000);
            else say("Мозг занят",MEDVE_ZOO_ART_SAD,now+1600);
        }
        tick(NULL);
        return;
    }
    if (*arg==ACT_CLOCK) {
        if (!wall.epoch) zoo_clock=(medve_zoo_life_clock_t)((zoo_clock+1)%3);
        tick(NULL);
        return;
    }
    const medve_zoo_life_stage_t stage=medve_zoo_life_stage(&active->life);
    if (stage==MEDVE_ZOO_LIFE_EGG && *arg==ACT_TOUCH) {
        lv_indev_t *indev=lv_indev_active();
        if (!indev) return;
        lv_area_t region;
        lv_point_t point;
        lv_obj_get_coords(canvas,&region);
        lv_indev_get_point(indev,&point);
        const int x=point.x-region.x1-DEFAULT_X, y=point.y-region.y1-FEET;
        if (x<=-34 || x>=34 || y<=-65 || y>=7 || !medve_zoo_life_warm_egg(&active->life)) return;
        const medve_zoo_life_stage_t warmed=medve_zoo_life_stage(&active->life);
        if (warmed!=stage) stage_changed(warmed,now);
        else {
            action_changed(now);
            say("Яйцу теплее",MEDVE_ZOO_ART_IDLE,now+850);
        }
        tick(NULL);
        return;
    }
    if (!care_stage(stage)) return;
    if (*arg==ACT_BED) {
        if (medve_zoo_companion_active()) companion_stop();
        if (sleeping()) {
            active->manual_sleep=false;
            active->care.asleep=active->care.nap=false;
            (void)medve_vida_wake(&active->vida,now);
            say("Просыпаюсь!",MEDVE_ZOO_ART_SURPRISED,now+1600);
        } else {
            active->manual_sleep=active->care.asleep=true;
            (void)medve_vida_allow_sleep(&active->vida,now);
            reaction_until=0;
        }
        action_changed(now);
    } else if (*arg==ACT_WALK) {
        medve_vida_random_t rng=vida_rng();
        if (sleeping()) say("Питомец спит",MEDVE_ZOO_ART_ASLEEP,now+1600);
        else if (medve_vida_walk_start(&active->vida,now,stage==MEDVE_ZOO_LIFE_ELDER,&rng)) {
            if(companion_motion==MEDVE_VIDA_CUE_HIDE)companion_motion=MEDVE_VIDA_CUE_COUNT;
            say("Пойдём гулять!",MEDVE_ZOO_ART_HAPPY,now+1800);
        }
    } else {
        if (*arg==ACT_TOUCH) {
            lv_indev_t *indev=lv_indev_active();
            if (!indev) return;
            lv_area_t region;
            lv_point_t point;
            lv_obj_get_coords(canvas,&region);
            lv_indev_get_point(indev,&point);
            if (!medve_zoo_art_hit_scaled(actor->id,stage,(medve_zoo_art_pose_t)old_pose,
                                   old_x,old_y,old_flip,
                                   point.x-region.x1,point.y-region.y1,old_sx,old_sy)) return;
        }
        static const medve_zoo_care_action_t mapping[] = {
            [ACT_FEED]=MEDVE_ZOO_CARE_FEED,[ACT_AFFECTION]=MEDVE_ZOO_CARE_AFFECTION,
            [ACT_BATH]=MEDVE_ZOO_CARE_BATH,[ACT_MEDICINE]=MEDVE_ZOO_CARE_MEDICINE,
            [ACT_TOUCH]=MEDVE_ZOO_CARE_BODY_TOUCH,
        };
        if ((unsigned)*arg>=sizeof(mapping)/sizeof(mapping[0])) return;
        const medve_zoo_care_result_t result=
            medve_zoo_care_apply(&active->care,mapping[*arg],sleeping());
        if (result==MEDVE_ZOO_CARE_APPLIED) {
            action_changed(now);
            companion_motion=MEDVE_VIDA_CUE_COUNT;
            if (*arg==ACT_FEED) (void)medve_zoo_companion_event(MEDVE_EVENT_COMIDA,now);
            else if (*arg==ACT_TOUCH || *arg==ACT_AFFECTION)
                (void)medve_zoo_companion_event(MEDVE_EVENT_CARINHO,now);
            if (*arg==ACT_TOUCH && sleeping()) {
                active->manual_sleep=active->care.asleep=active->care.nap=false;
                (void)medve_vida_wake(&active->vida,now);
            }
            const char *line=*arg==ACT_FEED?"Ням-ням!":
                             *arg==ACT_BATH?"Теперь чисто!":
                             *arg==ACT_MEDICINE?"Стало лучше":"Спасибо!";
            say(line,*arg==ACT_FEED?MEDVE_ZOO_ART_EAT:MEDVE_ZOO_ART_HAPPY,now+1700);
        } else if (result==MEDVE_ZOO_CARE_FULL)
            say("Питомец уже сыт",MEDVE_ZOO_ART_SURPRISED,now+1800);
        else if (result==MEDVE_ZOO_CARE_NOT_SICK)
            say("Лекарство не нужно",MEDVE_ZOO_ART_IDLE,now+1800);
        else if (result==MEDVE_ZOO_CARE_SLEEPING)
            say("Питомец спит",MEDVE_ZOO_ART_ASLEEP,now+1600);
    }
    tick(NULL);
}
static lv_obj_t *label(lv_obj_t *parent,const char *text,int x,int y,int w)
{
    lv_obj_t *out=lv_label_create(parent);
    lv_obj_set_style_text_font(out,&medve_ru_font,0);
    lv_obj_set_style_text_align(out,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_pos(out,x,y);
    lv_obj_set_width(out,w);
    lv_label_set_text(out,text);
    return out;
}
static lv_obj_t *button(lv_obj_t *parent,const char *text,int x,int y,int w,int h,action_t action)
{
    lv_obj_t *b=lv_button_create(parent);
    controls[action]=b;
    lv_obj_set_pos(b,x,y);
    lv_obj_set_size(b,w,h);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x0F766E),0);
    lv_obj_t *l=label(b,text,0,0,w-4);
    medve_touch_caption(b,l,w);
    lv_obj_center(l);
    lv_obj_add_event_cb(b,clicked,LV_EVENT_CLICKED,&action_args[action]);
    return l;
}
static bool create(void)
{
    pixels=heap_caps_calloc(W*H,sizeof(*pixels),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!pixels) return false;
    page=lv_obj_create(NULL);
    lv_obj_remove_flag(page,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(page,0,0);
    lv_obj_set_style_border_width(page,0,0);
    lv_obj_set_style_bg_color(page,lv_color_hex(0x111827),0);
    lv_obj_set_style_text_color(page,lv_color_hex(0xF8FAFC),0);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    title=label(page,"",12,11,157);
    lv_obj_set_style_text_font(title,MEDVE_TOUCH_FONT,0);
    clock_label=button(page,"Время",175,6,86,48,ACT_CLOCK);
    (void)button(page,"Назад",269,6,87,48,ACT_BACK);
    canvas=lv_canvas_create(page);
    lv_obj_align(canvas,LV_ALIGN_TOP_MID,0,58);
#else
    title=label(page,"",3,10,99);
    clock_label=button(page,"Время",104,9,47,24,ACT_CLOCK);
    (void)button(page,"Назад",153,9,47,24,ACT_BACK);
    canvas=lv_canvas_create(page);
    lv_obj_set_pos(canvas,0,34);
#endif
    lv_canvas_set_buffer(canvas,pixels,W,H,LV_COLOR_FORMAT_RGB565);
    lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas,clicked,LV_EVENT_CLICKED,&action_args[ACT_TOUCH]);
    lv_obj_add_event_cb(canvas,teach_canvas,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(canvas,teach_canvas,LV_EVENT_PRESSING,NULL);
    lv_obj_add_event_cb(canvas,teach_canvas,LV_EVENT_RELEASED,NULL);
    lv_obj_add_event_cb(canvas,teach_canvas,LV_EVENT_PRESS_LOST,NULL);
    lv_obj_add_event_cb(canvas,roam_contact,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(canvas,roam_contact,LV_EVENT_PRESSING,NULL);
    lv_obj_add_event_cb(canvas,roam_contact,LV_EVENT_RELEASED,NULL);
    lv_obj_add_event_cb(canvas,roam_contact,LV_EVENT_PRESS_LOST,NULL);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    message=label(page,"",12,177,344);
    stats=label(page,"",12,227,344);
    lv_obj_set_style_text_font(message,MEDVE_TOUCH_FONT,0);
    lv_obj_set_style_text_font(stats,MEDVE_TOUCH_FONT,0);
    /* Scroll the controls, not the animal: dragging the canvas is gameplay. */
    lv_obj_t *actions=lv_obj_create(page);
    lv_obj_set_pos(actions,12,281);
    lv_obj_set_size(actions,344,161);
    lv_obj_set_style_pad_all(actions,0,0);
    lv_obj_set_style_border_width(actions,0,0);
    lv_obj_set_style_bg_opa(actions,LV_OPA_TRANSP,0);
    lv_obj_set_scroll_dir(actions,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(actions,LV_SCROLLBAR_MODE_ON);
    (void)button(actions,"Кормить",0,0,163,72,ACT_FEED);
    (void)button(actions,"Ласка",173,0,163,72,ACT_AFFECTION);
    (void)button(actions,"Купать",0,80,163,72,ACT_BATH);
    (void)button(actions,"Лечить",173,80,163,72,ACT_MEDICINE);
    walk_label=button(actions,"Шаг",0,160,163,72,ACT_WALK);
    roam_label=button(actions,"Гуляшки",173,160,163,72,ACT_EXPLORE);
    bed_label=button(actions,"Спать",0,240,163,72,ACT_BED);
    mode_label=button(actions,"Сам",173,240,163,72,ACT_MODE);
    (void)button(actions,"Ум",0,320,163,72,ACT_BRAIN_DIAG);
#else
    message=label(page,"",3,152,234);
    stats=label(page,"",3,178,234);
    (void)button(page,"Кормить",5,217,112,29,ACT_FEED);
    (void)button(page,"Ласка",123,217,112,29,ACT_AFFECTION);
    (void)button(page,"Купать",5,250,112,29,ACT_BATH);
    (void)button(page,"Лечить",123,250,112,29,ACT_MEDICINE);
    walk_label=button(page,"Шаг",5,283,46,29,ACT_WALK);
    roam_label=button(page,"Гуляшки",54,283,76,29,ACT_EXPLORE);
    mode_label=button(page,"Сам",133,283,42,29,ACT_MODE);
    bed_label=button(page,"Спать",178,283,57,29,ACT_BED);
#endif
    lv_obj_add_flag(controls[ACT_MODE],LV_OBJ_FLAG_HIDDEN);
    brain_panel=lv_obj_create(page);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_size(brain_panel,368,330);
    lv_obj_set_pos(brain_panel,0,58);
#else
    lv_obj_set_size(brain_panel,240,266);
    lv_obj_set_pos(brain_panel,0,54);
#endif
    lv_obj_set_style_pad_all(brain_panel,0,0);
    lv_obj_set_style_border_width(brain_panel,0,0);
    lv_obj_set_style_bg_color(brain_panel,lv_color_hex(0x111827),0);
    lv_obj_remove_flag(brain_panel,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(brain_panel,LV_OBJ_FLAG_CLICKABLE);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    (void)label(brain_panel,"Режим «Сам»",12,15,344);
    brain_text=label(brain_panel,"",12,46,344);
    brain_panel_show(false);
    lv_obj_set_height(brain_panel,384);
#else
    (void)label(brain_panel,"Режим «Сам»",5,15,230);
    brain_text=label(brain_panel,"",6,46,228);
    brain_panel_show(false);
    (void)button(page,"Ум",202,28,36,24,ACT_BRAIN_DIAG);
#endif
    lv_obj_add_flag(controls[ACT_BRAIN_DIAG],LV_OBJ_FLAG_HIDDEN);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    for (unsigned i=0;i<ACT_COUNT;++i)
        if (controls[i] && lv_obj_get_parent(controls[i])==actions)
            lv_obj_remove_flag(controls[i],LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
#endif
    if (medve_game_drawer_create(&zoo_drawer,page,close_zoo_resident,NULL)) {
        zoo_drawer.scene_at=zoo_drawer_scene_at;
        zoo_drawer.scene_changed=zoo_drawer_scene_changed;
    }
    (void)lv_timer_create(tick,80,NULL);
    return true;
}
/* Recover only on entry. Same boot uses monotonic elapsed; a cold
 * entry requires two plausible, increasing UTC timestamps. The source
 * caps care catch-up at 480 ticks and never departs during catch-up. */
static void recover(uint64_t seconds,int64_t now)
{
    if (seconds<60 || !writable()) return;
    medve_zoo_life_offline_t plan;
    const double age=active->life.age_minutes;
    if (!medve_zoo_life_recover_offline(&active->life,1,1+seconds,true,&plan)) return;
    if (active->life.age_minutes<age) active->life.age_minutes=age;
    const medve_zoo_life_stage_t stage=medve_zoo_life_stage(&active->life);
    if (care_stage(stage)) {
        const bool night=wall.epoch && wall.phase==MEDVE_ZOO_CLOCK_NIGHT;
        for (unsigned i=0;i<plan.care_minutes;++i)
            (void)medve_zoo_care_tick_minute(&active->care,night,true,unit,active,NULL);
        if (wall.epoch) {
            active->care.asleep=night;
            active->care.nap=false;
            active->manual_sleep=false;
        } else {
            active->manual_sleep=active->manual_sleep && active->care.asleep;
        }
    }
    action_changed(now);
    active->action_due=now;
}
static medve_zoo_open_result_t game_open(const medve_zoo_pet_t *animal,lv_obj_t *back,bool surprise)
{
    if (!animal || animal->playable || !medve_zoo_art_has(animal->id) || !back)
        return MEDVE_ZOO_OPEN_UNAVAILABLE;
    size_t i=0;
    while (i<medve_zoo_count() && medve_zoo_at(i)!=animal) ++i;
    if (i>=MEDVE_ZOO_PET_COUNT) return MEDVE_ZOO_OPEN_UNAVAILABLE;
    const int64_t now=uptime_ms();
    wall_checked=now-1000;
    refresh_clock(now);
    resident_t *resident=&residents[i];
    uint64_t away=0;
    if (!resident->initialized) {
        medve_zoo_care_init(&resident->care);
        resident->rng=UINT32_C(0xA341316C)^(uint32_t)(i+1)^(uint32_t)now;
        if (!resident->rng) resident->rng=UINT32_C(0xA341316C);
        (void)medve_zoo_life_init(&resident->life,adult_days(resident));
        resident->saved_epoch=0;
        resident->loaded=medve_zoo_nvs_load_status(animal->id,&resident->care,&resident->life,
                                                  &resident->saved_epoch);
        if (surprise && (resident->loaded!=MEDVE_ZOO_SAVE_EMPTY &&
            (resident->loaded!=MEDVE_ZOO_SAVE_VALID ||
             (medve_zoo_life_stage(&resident->life)!=MEDVE_ZOO_LIFE_EGG &&
              medve_zoo_life_stage(&resident->life)!=MEDVE_ZOO_LIFE_JUVENILE))))
            return MEDVE_ZOO_OPEN_UNAVAILABLE;
        const bool anchored=!surprise && resident->loaded==MEDVE_ZOO_SAVE_VALID &&
                            medve_zoo_epoch_usable(resident->saved_epoch);
        /* Keep the cold state and its UTC anchor together. Do not start
         * gameplay or mark initialized; the next attempt rereads NVS. */
        if (anchored && !wall.epoch) return MEDVE_ZOO_OPEN_NEEDS_CLOCK;
        if (!page && !create()) return MEDVE_ZOO_OPEN_UNAVAILABLE;
        active=resident;
        medve_explore_init(&active->roam,now);
        if (active->loaded==MEDVE_ZOO_SAVE_EMPTY) action_changed(now);
        active->manual_sleep=!wall.epoch&&active->care.asleep&&!active->care.nap;
        active->last_saved=now;
        active->saved_age=active->life.age_minutes;
        active->initialized=true;
        if (anchored && wall.epoch>active->saved_epoch &&
            wall.epoch-active->saved_epoch<=UINT64_C(366)*86400)
            away=wall.epoch-active->saved_epoch;
    } else {
        active=resident;
        if (active->closed && now>active->closed_at)
            away=(uint64_t)(now-active->closed_at)/1000;
    }
    actor=animal;
    return_page=back;
    medve_game_drawer_reset(&zoo_drawer);
    zoo_scene_override=false;
    companion_stop();
    teach_suppress_click=false;
    companion_warning=false;
    active->closed=false;
    surprise_hidden=surprise;
    surprise_retry=0;
    if (!surprise) recover(away,now);
    (void)medve_vida_init(&active->vida,now,DEFAULT_X);
    if (sleeping()) (void)medve_vida_restore_sleep(&active->vida,now);
    active->next_minute=now+60000;
    active->last_tick=now;
    stats_shown[0]='\0';
    reaction_until=0;
    old_pose=stage_shown=-1;
    bed_shown=!sleeping();
    lv_label_set_text(title,surprise ? "Сюрприз" : animal->name_ru);
    lv_screen_load(page);
    tick(NULL);
    return MEDVE_ZOO_OPEN_OK;
}

medve_zoo_open_result_t medve_zoo_game_open(const medve_zoo_pet_t *animal,lv_obj_t *back)
{
    if (!animal || !animal->id || animal->playable) return MEDVE_ZOO_OPEN_UNAVAILABLE;
    char reserved[MEDVE_ZOO_SURPRISE_ID_BYTES];
    const medve_zoo_save_status_t marker=medve_zoo_surprise_load(reserved);
    if (marker==MEDVE_ZOO_SAVE_INVALID ||
        (marker==MEDVE_ZOO_SAVE_UNAVAILABLE && medve_storage_is_mounted()))
        return MEDVE_ZOO_OPEN_UNAVAILABLE;
    if (marker==MEDVE_ZOO_SAVE_VALID) {
        medve_zoo_life_t life;
        medve_zoo_care_t care;
        uint64_t epoch;
        /* Block all unused named slots equally so tapping rows cannot tell
         * a child what is in the egg. Existing residents remain accessible. */
        if (!strcmp(reserved,animal->id) ||
            medve_zoo_nvs_load_status(animal->id,&care,&life,&epoch)==MEDVE_ZOO_SAVE_EMPTY)
            return MEDVE_ZOO_OPEN_SURPRISE_PENDING;
    }
    return game_open(animal,back,false);
}
medve_zoo_open_result_t medve_zoo_game_surprise_open(lv_obj_t *back)
{
    if (!back || active) return MEDVE_ZOO_OPEN_UNAVAILABLE;
    char reserved[MEDVE_ZOO_SURPRISE_ID_BYTES];
    const medve_zoo_save_status_t state=medve_zoo_surprise_load(reserved);
    if (state==MEDVE_ZOO_SAVE_VALID) {
        for (size_t i=0;i<medve_zoo_count();++i) {
            const medve_zoo_pet_t *pet=medve_zoo_at(i);
            if (!pet->playable && !strcmp(pet->id,reserved)) return game_open(pet,back,true);
        }
        return MEDVE_ZOO_OPEN_UNAVAILABLE;
    }
    if (state!=MEDVE_ZOO_SAVE_EMPTY || !medve_storage_is_mounted()) return MEDVE_ZOO_OPEN_UNAVAILABLE;
    const medve_zoo_pet_t *free_slots[MEDVE_ZOO_PET_COUNT];
    unsigned count=0;
    for (size_t i=0;i<medve_zoo_count();++i) {
        const medve_zoo_pet_t *pet=medve_zoo_at(i);
        if (!pet->playable && !residents[i].initialized &&
            medve_zoo_surprise_slot_empty(pet->id)) free_slots[count++]=pet;
    }
    if (!count) return MEDVE_ZOO_OPEN_NO_EMPTY_SLOTS;
    /* Rejection sampling avoids modulo bias, including for three slots. */
    uint32_t random;
    const uint32_t threshold=(0u-count)%count;
    do random=esp_random(); while (random<threshold);
    const medve_zoo_pet_t *pet=free_slots[random%count];
    if (!medve_zoo_surprise_reserve(pet->id)) return MEDVE_ZOO_OPEN_UNAVAILABLE;
    return game_open(pet,back,true);
}
