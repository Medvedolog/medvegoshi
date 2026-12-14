/* Compile the real adult Zoo controller with LVGL/clock/NVS test doubles.
 * This is a wiring and identity test, not a simulator of the physical panel. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/zoo_game_screen.c"
#include "../main/zoo_ui.c"
#include "arcade_screen.h"

const lv_font_t medve_ru_font={0};
static medve_zoo_perf_t mock_perf;
void medve_zoo_perf_painted(int64_t begin)
{
    if(medve_perf_segment(&mock_perf,medve_zoo_game_perf_mode(),begin))
        assert(medve_perf_record(&mock_perf.paint,begin,esp_timer_get_time()));
}
static void test_perf(void)
{
    medve_zoo_perf_t p={0};
    assert(medve_perf_segment(&p,MEDVE_ZOO_PERF_CARE,1000));
    assert(!medve_perf_record(&p.paint,900,899));
    for(unsigned i=0;i<95;++i)assert(medve_perf_record(&p.paint,1000,1900));
    for(unsigned i=0;i<4;++i)assert(medve_perf_record(&p.paint,1000,7400));
    assert(medve_perf_record(&p.paint,1000,81001));
    assert(p.paint.n==100 && p.paint.max_us==80001 && p.paint.total_us==191101);
    assert(medve_perf_quantile_bound(&p.paint,50)==1000 &&
           medve_perf_quantile_bound(&p.paint,95)==1000 &&
           medve_perf_quantile_bound(&p.paint,96)==8000 &&
           medve_perf_quantile_bound(&p.paint,100)==80001);
    assert(medve_perf_segment(&p,MEDVE_ZOO_PERF_CARE,2000) && p.began==1000 && p.paint.n==100);
    assert(medve_perf_segment(&p,MEDVE_ZOO_PERF_EXPLORE,2500) && p.began==2500 && p.paint.n==0);
    assert(!medve_perf_segment(&p,MEDVE_ZOO_PERF_OFF,3000));
    assert(medve_perf_segment(&p,MEDVE_ZOO_PERF_CARE,3500));
    assert(medve_perf_segment(&p,MEDVE_ZOO_PERF_CARE,3400) && p.began==3400);
    assert(!medve_perf_segment(&p,MEDVE_ZOO_PERF_CARE,-1));
}
static lv_obj_t objects[205], *visible;
static size_t objects_used, write_count, invalidations, allocations;
static int64_t mock_us;
static unsigned time_applied, pip_routes, ryska_routes;
static medve_zoo_calendar_t applied;
void medve_ui_home(void) { visible=NULL; }
void medve_pip_screen_open_with_back(lv_obj_t *back) { assert(back==zoo_list_page);++pip_routes; }
void medve_ryska_screen_open_with_back(lv_obj_t *back) { assert(back==zoo_list_page);++ryska_routes; }
bool medve_zoo_wall_clock_set(const medve_zoo_calendar_t *d){++time_applied;applied=*d;return true;}
bool medve_zoo_wall_clock_get(medve_zoo_calendar_t *d)
{
    *d=(medve_zoo_calendar_t){.year=2028,.month=2,.day=29,.hour=23,.minute=59,.utc_offset_min=180};
    return true;
}
unsigned medve_zoo_calendar_month_days(int year,int month)
{
    assert(month==2);
    return year==2028?29:28;
}
static bool fail_save;
static unsigned zoo_sound_count,zoo_sound_bits;
bool medve_audio_zoo_enqueue(unsigned mask)
{
    assert(mask);
    zoo_sound_bits=mask;
    ++zoo_sound_count;
    return false; /* emulate a full queue; rendering and collection continue */
}
static medve_zoo_wall_clock_t mock_wall;
medve_zoo_wall_clock_t medve_zoo_wall_clock_read(void){return mock_wall;}
bool medve_zoo_epoch_usable(uint64_t e){return e>=UINT64_C(1704067200)&&e<UINT64_C(4102444800);}
static lv_indev_t input;
static lv_obj_t *make(lv_obj_t *parent)
{
    assert(objects_used<sizeof objects/sizeof objects[0]);
    lv_obj_t *obj=&objects[objects_used++];
    obj->parent=parent;
    return obj;
}
lv_obj_t *lv_obj_get_child(const lv_obj_t *parent,int index)
{
    for(size_t i=0;i<objects_used;++i)
        if(objects[i].parent==parent && index--==0)return &objects[i];
    return NULL;
}
lv_obj_t *lv_obj_create(lv_obj_t *p) { return make(p); }
lv_obj_t *lv_label_create(lv_obj_t *p) { return make(p); }
lv_obj_t *lv_button_create(lv_obj_t *p) { return make(p); }
lv_obj_t *lv_image_create(lv_obj_t *p) { return make(p); }
void lv_image_set_src(lv_obj_t *o,const void *src) { o->image_src=src; }
lv_obj_t *lv_canvas_create(lv_obj_t *p) { lv_obj_t *o=make(p);o->canvas=true;return o; }
#define STUB1(name,a) void name(a x){(void)x;}
#define STUB2(name,a,b) void name(a x,b y){(void)x;(void)y;}
#define STUB3(name,a,b,c) void name(a x,b y,c z){(void)x;(void)y;(void)z;}
STUB3(lv_obj_set_style_text_font,lv_obj_t *,const lv_font_t *,int)
STUB3(lv_obj_set_style_text_align,lv_obj_t *,int,int)
STUB3(lv_obj_set_style_bg_color,lv_obj_t *,uint32_t,int)
STUB3(lv_obj_set_style_text_color,lv_obj_t *,uint32_t,int)
STUB3(lv_obj_set_style_pad_all,lv_obj_t *,int,int)
STUB3(lv_obj_set_style_border_width,lv_obj_t *,int,int)
void lv_obj_set_size(lv_obj_t *o,int w,int h){o->w=w;o->h=h;}
STUB2(lv_obj_set_width,lv_obj_t *,int)
void lv_obj_remove_flag(lv_obj_t *o,int flag)
{ if (flag&LV_OBJ_FLAG_HIDDEN) o->hidden=false; if (flag&LV_OBJ_FLAG_PRESS_LOCK) o->press_lock=false; }
void lv_obj_add_flag(lv_obj_t *o,int flag)
{ if (flag&LV_OBJ_FLAG_HIDDEN) o->hidden=true; if (flag&LV_OBJ_FLAG_PRESS_LOCK) o->press_lock=true; }
bool lv_obj_has_flag(const lv_obj_t *o,int flag){return (flag&LV_OBJ_FLAG_PRESS_LOCK) && o->press_lock;}
STUB1(lv_obj_center,lv_obj_t *)
STUB2(lv_label_set_long_mode,lv_obj_t *,int)
STUB3(lv_obj_set_style_radius,lv_obj_t *,int,int)
STUB3(lv_obj_set_style_pad_row,lv_obj_t *,int,int)
STUB2(lv_obj_set_scroll_dir,lv_obj_t *,int)
STUB2(lv_obj_set_scrollbar_mode,lv_obj_t *,int)
STUB2(lv_obj_set_flex_flow,lv_obj_t *,int)
void lv_obj_align(lv_obj_t *o,int mode,int x,int y){(void)mode;lv_obj_set_pos(o,x,y);}
void lv_obj_add_state(lv_obj_t *o,int state){assert(state==LV_STATE_DISABLED);o->disabled=true;}
void lv_obj_remove_state(lv_obj_t *o,int state){assert(state==LV_STATE_DISABLED);o->disabled=false;}
void lv_obj_set_pos(lv_obj_t *o,int x,int y){o->x=x;o->y=y;}
static unsigned event_slot(int kind)
{
    assert(kind==LV_EVENT_CLICKED || (kind>=LV_EVENT_PRESSED && kind<=LV_EVENT_PRESS_LOST));
    return kind==LV_EVENT_CLICKED?0u:(unsigned)(kind-LV_EVENT_PRESSED+1);
}
void lv_obj_add_event_cb(lv_obj_t *o,lv_event_cb_t cb,int kind,void *arg)
{
    assert(o&&cb);
    o->events[event_slot(kind)]=(event_sink_t){.call=cb,.ctx=arg};
}
static void fire(lv_obj_t *o,int kind)
{
    const event_sink_t sink=o->events[event_slot(kind)];
    assert(sink.call);
    lv_event_t event={.user_data=sink.ctx,.code=kind};
    sink.call(&event);
}
static lv_obj_t *button_text(lv_obj_t *owner,const char *label)
{
    for(size_t i=0;i<objects_used;++i)
        if(objects[i].parent==owner && objects[i].events[0].call) {
            lv_obj_t *caption=lv_obj_get_child(&objects[i],0);
            if(caption && !strcmp(caption->text,label))return &objects[i];
        }
    return NULL;
}
static lv_obj_t *child_width(lv_obj_t *owner,int width)
{
    for(size_t i=0;i<objects_used;++i)
        if(objects[i].parent==owner && objects[i].w==width)return &objects[i];
    return NULL;
}
void lv_obj_get_coords(const lv_obj_t *o,lv_area_t *a)
{ *a=(lv_area_t){.x1=o->x,.y1=o->y}; }
void lv_obj_invalidate(lv_obj_t *o){assert(o->canvas);++invalidations;}
void lv_canvas_set_buffer(lv_obj_t *o,void *buf,int w,int h,int format)
{ assert(o->canvas&&buf&&w==240&&h==116&&format==LV_COLOR_FORMAT_RGB565); }
void lv_label_set_text(lv_obj_t *o,const char *s)
{ assert(strlen(s)<sizeof o->text);strcpy(o->text,s); }
const char *lv_label_get_text(const lv_obj_t *o){return o->text;}
lv_obj_t *lv_screen_active(void){return visible;}
void lv_screen_load(lv_obj_t *o){visible=o;}
static lv_timer_cb_t arcade_tick;
lv_timer_t *lv_timer_create(lv_timer_cb_t cb,uint32_t period,void *ctx)
{
    static lv_timer_t timer;
    assert(cb&&(period==20||period==80||period==300)&&!ctx);
    if(period==20)arcade_tick=cb;
    return &timer;
}
uint32_t esp_random(void)
{
    static uint32_t v=41;
    return 11u*(++v);
}
lv_indev_t *lv_indev_active(void){return &input;}
void lv_indev_get_point(const lv_indev_t *i,lv_point_t *point){*point=i->point;}
void *lv_event_get_user_data(lv_event_t *e){return e->user_data;}
lv_event_code_t lv_event_get_code(lv_event_t *e){return e->code;}
uint32_t lv_color_hex(uint32_t v){return v;}
int64_t esp_timer_get_time(void){return mock_us;}
void *heap_caps_calloc(size_t n,size_t size,unsigned caps)
{ assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++allocations;return calloc(n,size); }
static size_t index_of(const char *id)
{
    for(size_t i=0;i<medve_zoo_count();++i)
        if (!strcmp(id,medve_zoo_at(i)->id)) return i;
    assert(0);
    return 0;
}
static medve_zoo_care_t stored[MEDVE_ZOO_PET_COUNT];
static bool saved[MEDVE_ZOO_PET_COUNT];
static uint8_t persisted[MEDVE_ZOO_PET_COUNT][MEDVE_ZOO_TIMED_WIRE_BYTES];
static uint64_t saved_time[MEDVE_ZOO_PET_COUNT];
static medve_zoo_life_t saved_life[MEDVE_ZOO_PET_COUNT];
medve_zoo_save_status_t medve_zoo_nvs_load_status(const char *id,medve_zoo_care_t *out,medve_zoo_life_t *life,uint64_t *epoch)
{
    size_t i=index_of(id);
    if (!saved[i]) return MEDVE_ZOO_SAVE_EMPTY;
    return medve_zoo_timed_decode(id,persisted[i],sizeof persisted[i],out,life,epoch)
        ? MEDVE_ZOO_SAVE_VALID : MEDVE_ZOO_SAVE_INVALID;
}
bool medve_zoo_nvs_save(const char *id,const medve_zoo_care_t *state,const medve_zoo_life_t *life,uint64_t epoch)
{
    size_t i=index_of(id);assert(!medve_zoo_at(i)->playable);
    if (fail_save) return false;
    if (medve_zoo_timed_encode(id,state,life,epoch,persisted[i],sizeof persisted[i])
        != sizeof persisted[i]) return false;
    assert(medve_zoo_timed_decode(id,persisted[i],sizeof persisted[i],
                                &stored[i],&saved_life[i],&saved_time[i]));
    saved[i]=true;++write_count;return true;
}
bool medve_storage_is_mounted(void) { return true; }
static char surprise_marker[MEDVE_ZOO_SURPRISE_ID_BYTES];
static bool fail_surprise_finish, blocked_brain[MEDVE_ZOO_PET_COUNT];
static unsigned surprises_created;
medve_zoo_save_status_t medve_zoo_surprise_load(char out[MEDVE_ZOO_SURPRISE_ID_BYTES])
{
    strcpy(out,surprise_marker);
    return out[0]?MEDVE_ZOO_SAVE_VALID:MEDVE_ZOO_SAVE_EMPTY;
}
bool medve_zoo_surprise_slot_empty(const char *id)
{ const size_t i=index_of(id);return !saved[i] && !blocked_brain[i]; }
bool medve_zoo_surprise_reserve(const char *id)
{
    if (surprise_marker[0] || !medve_zoo_surprise_slot_empty(id)) return false;
    strcpy(surprise_marker,id);
    ++surprises_created;
    return true;
}
bool medve_zoo_surprise_finish(const char *id)
{
    if (fail_surprise_finish || strcmp(id,surprise_marker) || !saved[index_of(id)] ||
        medve_zoo_life_stage(&saved_life[index_of(id)])!=MEDVE_ZOO_LIFE_JUVENILE) return false;
    surprise_marker[0]=0;
    return true;
}
static void mock_set_saved_epoch(size_t i,uint64_t epoch)
{
    assert(saved[i]);
    assert(medve_zoo_timed_encode(medve_zoo_at(i)->id,&stored[i],&saved_life[i],epoch,
                                persisted[i],sizeof persisted[i])==sizeof persisted[i]);
    saved_time[i]=epoch;
}
/* The shared sheet already has its own LVGL wiring; here exercise
 * the real Zoo controller behind its pause/continue/leave contract. */
bool medve_game_drawer_create(medve_game_drawer_t *d,lv_obj_t *owner,
                              void (*leave)(void *),void *ctx)
{
    assert(d && owner && leave);
    d->panel=owner;d->leave=leave;d->leave_ctx=ctx;
    d->scene_name=lv_label_create(owner);return true;
}
void medve_game_drawer_reset(medve_game_drawer_t *d){d->open=false;}
bool medve_game_drawer_busy(const medve_game_drawer_t *d){return d->open;}
static bool companion_ready, companion_running, has_result;
static unsigned brain_events, brain_starts, brain_carries;
static medve_reward_event_t last_event;
static const char *last_brain_actor;
static medve_zoo_companion_result_t brain_result;
static const char *fault_actor;
bool medve_zoo_companion_save_fault(const char *id)
{ return fault_actor && !strcmp(id,fault_actor); }
bool medve_zoo_companion_available(const char *id)
{
    const medve_zoo_pet_t *p=medve_zoo_find(id);
    return companion_ready && p && !p->playable;
}
bool medve_zoo_companion_start(const char *id)
{
    assert(medve_zoo_companion_available(id));
    last_brain_actor=id;++brain_starts;return companion_running=true;
}
void medve_zoo_companion_stop(void){companion_running=false;}
void medve_zoo_companion_idle(void){}
bool medve_zoo_companion_active(void){return companion_running;}
bool medve_zoo_companion_event(medve_reward_event_t e,int64_t t)
{
    assert(t==uptime_ms());
    if (!companion_running) return false;
    last_event=e;
    ++brain_events;
    return true;
}
bool medve_zoo_companion_carry(int64_t t)
{
    assert(t==uptime_ms());
    if(!companion_running)return false;
    ++brain_carries;return true;
}
static int brain_minute=-2;
static bool brain_weekend, brain_night;
void medve_zoo_companion_tick(int64_t t,int minute,bool weekend,bool night)
{
    (void)t;
    brain_minute=minute;brain_weekend=weekend;brain_night=night;
}
bool medve_zoo_companion_take(medve_zoo_companion_result_t *out)
{
    if (!has_result) return false;
    has_result=false;
    *out=brain_result;return true;
}
static void tap(action_t action)
{
    lv_event_t e={.user_data=&action_args[action]};
    clicked(&e);
}
int main(void)
{
    test_perf();
    lv_obj_t home={0};
    unsigned adult=0, dedicated=0;
    for(size_t i=0;i<medve_zoo_count();++i){
        const medve_zoo_pet_t *p=medve_zoo_at(i);
        if (p->playable) { assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_UNAVAILABLE);++dedicated;continue; }
        ++adult;mock_us+=5000000;
        assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&visible==page&&active==&residents[i]);
        assert(!strcmp(title->text,p->name_ru)&&active->care.satiety==80);
        assert(mock_perf.mode==MEDVE_ZOO_PERF_CARE && medve_zoo_game_perf_mode()==MEDVE_ZOO_PERF_CARE);
        const uint32_t first_paint=mock_perf.paint.n;
        tick(NULL);
        assert(mock_perf.paint.n==first_paint); /* identical canvas, no frame counted */

        assert(old_stage==MEDVE_ZOO_LIFE_EGG && controls[ACT_FEED]->disabled);
        tap(ACT_FEED);
        assert(active->care.satiety==80);
        input.point=(lv_point_t){.x=1,.y=35};
        tap(ACT_TOUCH);assert(active->life.age_minutes==0);
        input.point=(lv_point_t){.x=120,.y=113};
        for (unsigned j=0;j<15;++j) tap(ACT_TOUCH);
        assert(old_cracked && old_stage==MEDVE_ZOO_LIFE_EGG);
        for (unsigned j=0;j<15;++j) tap(ACT_TOUCH);
        assert(old_stage==MEDVE_ZOO_LIFE_JUVENILE && !controls[ACT_FEED]->disabled);
        assert(saved_life[i].age_minutes==1440);
        /* Touch outside the actor does not award affection. */
        input.point=(lv_point_t){.x=1,.y=35};
        tap(ACT_TOUCH);assert(active->care.happiness==80);
        tap(ACT_FEED);assert(active->care.satiety==100&&active->dirty);
        tap(ACT_BED);assert(active->care.asleep&&!strcmp(bed_label->text,"Будить"));
        tap(ACT_AFFECTION);assert(active->care.happiness==80);
        mock_us+=3100000;tick(NULL);mock_us+=80000;tick(NULL);
        assert(old_pose==MEDVE_ZOO_ART_ASLEEP);
        tap(ACT_BACK);assert(visible==&home&&active==NULL&&saved[i]);
        assert(stored[i].asleep&&stored[i].satiety==100&&stored[i].happiness==80);
        assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&active->care.asleep);
        assert(old_pose==MEDVE_ZOO_ART_ASLEEP&&!active->vida.going_sleep);
        tap(ACT_BED);tap(ACT_AFFECTION);tap(ACT_WALK);
        assert(!active->care.asleep&&active->care.happiness==100&&
               active->vida.move==MEDVE_VIDA_WALK);
        /* Stop/reopen is still the same resident. A quick deliberate
         * bedtime overrides the automatic source wake grace. */
        const int64_t now=uptime_ms();
        assert(medve_vida_init(&active->vida,now,120));
        assert(medve_vida_wake(&active->vida,now));
        tap(ACT_BED);
        assert(active->vida.move==MEDVE_VIDA_YAWN);
        tap(ACT_BED);
        tap(ACT_BACK);
        assert(!stored[i].asleep&&stored[i].happiness==100);
        /* Simulate RAM loss but keep the exact saved MGZ3 bytes for every resident. */
        const size_t writes=write_count;
        memset(&residents[i],0,sizeof residents[i]);
        assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK);
        assert(old_stage==MEDVE_ZOO_LIFE_JUVENILE && active->care.happiness==100);
        assert(active->life.age_minutes==saved_life[i].age_minutes);
        tap(ACT_BACK);
        assert(write_count==writes);

    }
    assert(adult==12&&dedicated==2&&allocations==1&&write_count==36&&invalidations>adult);
    const medve_zoo_pet_t *p=medve_zoo_at(0);
    memset(&residents[0],0,sizeof residents[0]); /* power-on path */
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&old_stage==MEDVE_ZOO_LIFE_JUVENILE);
    assert(active->care.happiness==100 && active->life.age_minutes==saved_life[0].age_minutes);
    active->life.age_minutes=5760-0.01;
    mock_us+=1000000;tick(NULL);
    assert(old_stage==MEDVE_ZOO_LIFE_ADULT && saved_life[0].age_minutes>=5760);
    active->life.age_minutes=(4+active->life.adult_days)*1440-0.01;
    mock_us+=1000000;tick(NULL);
    assert(old_stage==MEDVE_ZOO_LIFE_ELDER);
    active->life.age_minutes=(9+active->life.adult_days)*1440;
    tick(NULL);assert(!active->life.departed);
    medve_scene_set(MEDVE_SCENE_NIGHT);
    tick(NULL);assert(!active->life.departed); /* cosmetic theme is not a clock */
    tap(ACT_CLOCK);assert(zoo_clock==MEDVE_ZOO_CLOCK_DAY&&!active->life.departed);
    tap(ACT_CLOCK);assert(zoo_clock==MEDVE_ZOO_CLOCK_NIGHT&&active->life.departed);
    assert(old_stage==MEDVE_ZOO_LIFE_STAR && controls[ACT_FEED]->disabled && saved_life[0].departed);
    tap(ACT_BACK);
    memset(&residents[0],0,sizeof residents[0]);
    zoo_clock=MEDVE_ZOO_CLOCK_UNKNOWN;
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&old_stage==MEDVE_ZOO_LIFE_STAR);
    const uint32_t rng=active->rng;
    fail_save=true;
    tap(ACT_CLOCK);assert(active->life.departed && active->rng==rng && active->failed && saved_life[0].departed);
    fail_save=false;
    tick(NULL);assert(active->life.departed); /* retry throttle */
    mock_us+=10000000;tick(NULL);
    assert(old_stage==MEDVE_ZOO_LIFE_EGG&&!saved_life[0].departed&&active->care.happiness==80);
    tap(ACT_BACK);
    memset(&residents[0],0,sizeof residents[0]);
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&old_stage==MEDVE_ZOO_LIFE_EGG);
    /* Natural 10-minute hatch: no taps and no guessed wall clock. */
    active->life.age_minutes=0;
    for (unsigned j=0;j<10;++j) {
        mock_us+=60000000;
        tick(NULL);
    }
    assert(old_stage==MEDVE_ZOO_LIFE_JUVENILE);
    tap(ACT_BACK);
    /* Time away while powered uses monotonic elapsed and cannot double replay. */
    zoo_clock=MEDVE_ZOO_CLOCK_UNKNOWN;
    const double pre=stored[0].satiety, a0=saved_life[0].age_minutes;
    mock_us+=UINT64_C(180000000);
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK);
    assert(active->life.age_minutes>=a0+3 && active->care.satiety<pre);
    tap(ACT_BACK);
    const double repeated=saved_life[0].age_minutes;
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&active->life.age_minutes==repeated);
    tap(ACT_BACK);

    /* A cold reboot with valid epoch replays once and uses local day/night. */
    mock_wall=(medve_zoo_wall_clock_t){.epoch=UINT64_C(1796716800),.hour=21,.minute=59,.phase=MEDVE_ZOO_CLOCK_DAY};
    mock_us+=1000000;
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK);
    action_changed(uptime_ms());
    tap(ACT_BACK);
    assert(saved_time[0]==mock_wall.epoch);
    memset(&residents[0],0,sizeof residents[0]);
    mock_wall.epoch+=180;mock_wall.hour=22;mock_wall.minute=2;mock_wall.phase=MEDVE_ZOO_CLOCK_NIGHT;
    mock_us+=1000000;
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&active->life.age_minutes>=repeated+3);
    assert(active->care.asleep && !active->care.nap && !strcmp(clock_label->text,"22:02"));
    assert(saved_time[0]==mock_wall.epoch);
    tap(ACT_BACK);
    const double cold=saved_life[0].age_minutes;
    memset(&residents[0],0,sizeof residents[0]);
    mock_wall.epoch-=3600;
    mock_us+=1000000;
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&active->life.age_minutes==cold);
    tap(ACT_BACK);
    mock_wall=(medve_zoo_wall_clock_t){0};
    mock_us+=1000000;
    companion_ready=true;
    const medve_zoo_pet_t *dog=medve_zoo_at(index_of("cachorro"));
    assert(medve_zoo_game_open(dog,&home)==MEDVE_ZOO_OPEN_OK);
    assert(!controls[ACT_MODE]->hidden && !strcmp(mode_label->text,"Сам"));
    tap(ACT_MODE);
    assert(companion_running && brain_starts==1 && !strcmp(last_brain_actor,"cachorro") && !strcmp(mode_label->text,"Стоп"));
    assert(brain_minute==-1 && !brain_weekend);
    assert(!controls[ACT_BRAIN_DIAG]->hidden && brain_panel->hidden);
    tap(ACT_BRAIN_DIAG);
    assert(!brain_panel->hidden && strstr(brain_text->text,"Жду данные"));
    const unsigned before_brain_feed=brain_events;
    tap(ACT_FEED);
    assert(brain_events==before_brain_feed);
    brain_result=(medve_zoo_companion_result_t){
        .timestamp=uptime_ms(),.ok=true,.diagnostics_valid=true,.local_minute=-1,
        .cue={.label_ru="Оглядывается"},
        .drives={[MEDVE_DRIVE_HUNGER]=321,[MEDVE_DRIVE_MOOD]=-230},
    };
    has_result=true;tick(NULL);
    assert(strstr(brain_text->text,"Оглядывается") && strstr(brain_text->text,"Голод 32"));
    assert(strstr(brain_text->text,"Настроение -23") && strstr(brain_text->text,"не задано"));
    mock_us+=3100000;tick(NULL);
    assert(strstr(brain_text->text,"Жду данные") && !strstr(brain_text->text,"Оглядывается"));
    tap(ACT_BRAIN_DIAG);
    assert(brain_panel->hidden && companion_running);
    mock_wall=(medve_zoo_wall_clock_t){.epoch=UINT64_C(1796716800),.hour=6,.minute=15,
        .phase=MEDVE_ZOO_CLOCK_DAY,.weekend=true};
    mock_us+=1000000;tick(NULL);
    assert(brain_minute==375 && brain_weekend && !brain_night);
    const struct { unsigned hour,minute; bool life_night,cerebro_night; } boundaries[]={
        {17,59,false,false},{18,0,false,true},{21,59,false,true},{22,0,true,true},
        {5,59,true,true},{6,0,false,false},
    };
    for (size_t j=0;j<sizeof boundaries/sizeof boundaries[0];++j) {
        mock_wall.epoch+=60;
        mock_wall.hour=boundaries[j].hour;
        mock_wall.minute=boundaries[j].minute;
        mock_wall.phase=boundaries[j].life_night ? MEDVE_ZOO_CLOCK_NIGHT : MEDVE_ZOO_CLOCK_DAY;
        mock_us+=1000000;tick(NULL);
        assert(brain_minute==(int)(mock_wall.hour*60+mock_wall.minute) && brain_weekend);
        assert(brain_night==boundaries[j].cerebro_night);
        assert((life_clock()==MEDVE_ZOO_CLOCK_NIGHT)==boundaries[j].life_night);
    }
    mock_wall=(medve_zoo_wall_clock_t){0};
    mock_us+=1000000;tick(NULL);
    assert(brain_minute==-1 && !brain_weekend && !brain_night);
    zoo_clock=MEDVE_ZOO_CLOCK_NIGHT;
    tick(NULL);
    assert(brain_minute==-1 && !brain_weekend && brain_night);
    zoo_clock=MEDVE_ZOO_CLOCK_UNKNOWN;
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=54,.motion=MEDVE_COMP_LOOK,.speech="Погладь|меня!"}};
    has_result=true;tick(NULL);
    assert(!strcmp(message->text,"Погладь меня!"));
    tap(ACT_AFFECTION);
    assert(brain_events==1);
    const double stats_before=active->care.happiness;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms()-6000,.ok=true,
        .cue={.started=true,.action=10,.motion=MEDVE_COMP_SLEEP}};
    has_result=true;tick(NULL);
    assert(!companion_sleep && active->care.happiness==stats_before);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=34,.motion=MEDVE_COMP_JUMP}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_JUMP);
    const int initial_y=old_y;
    mock_us+=400000;tick(NULL);
    assert(old_y<initial_y-15 && old_sy>1000);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_PARTY}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_PARTY && old_confetti_at==0);
    const size_t party_frames=invalidations;
    mock_us+=80000;tick(NULL);
    assert(invalidations>party_frames && old_confetti_at==80);
    tap(ACT_MODE);
    assert(!companion_running && companion_motion==MEDVE_VIDA_CUE_COUNT &&
           old_sy==1000 && old_confetti_at==-1);
    tap(ACT_MODE);
    assert(companion_running);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_SPIN}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_SPIN && old_sparkle_phase==-1);
    mock_us+=UINT64_C(1260000);tick(NULL);
    assert(old_sparkle_phase==-1);
    mock_us+=1000;tick(NULL);
    assert(old_sparkle_phase>=0);
    const int first_phase=old_sparkle_phase;
    mock_us+=120000;tick(NULL);
    assert(old_sparkle_phase==1-first_phase);
    mock_us+=420000;tick(NULL);
    assert(old_sparkle_phase==-1);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_DANCE}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_DANCE && old_notes_at==0);
    mock_us+=UINT64_C(4199000);tick(NULL);
    assert(old_notes_at==4199);
    mock_us+=1000;tick(NULL);
    assert(old_notes_at==-1);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_TREMBLE}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_TREMBLE && old_frost_at==0);
    const int frost_phase=old_frost_phase;
    mock_us+=150000;tick(NULL);
    assert(old_frost_at==150 && old_frost_phase==1-frost_phase);
    mock_us+=UINT64_C(2609000);tick(NULL);
    assert(old_frost_at==2759);
    mock_us+=1000;tick(NULL);
    assert(old_frost_at==-1 && old_frost_phase==-1);
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_SCAN}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_LOOK && old_sx==1000 && !old_flip);
    mock_us+=540000;tick(NULL);
    assert(old_sx==1000 && !old_flip);
    mock_us+=1000;tick(NULL);
    assert(old_sx==940 && old_flip && old_pose==MEDVE_ZOO_ART_SURPRISED);
    mock_us+=UINT64_C(1259000);tick(NULL);
    assert(old_sx==940 && !old_flip);
    mock_us+=UINT64_C(1260000);tick(NULL);
    assert(old_sx==1000 && !old_flip);
    /* Pick one reproducible RNG draw from the source's quiet scan range. */
    mock_us+=UINT64_C(541000);tick(NULL);
    uint32_t previous=active->rng, scan_seed=0;
    for (uint32_t seed=1;seed<100000;++seed) {
        active->rng=seed;
        const double chance=unit(active);
        if (chance>=0.35 && chance<0.5) {scan_seed=seed;break;}
    }
    active->rng=previous;
    assert(scan_seed);
    active->rng=scan_seed;
    companion_idle_after=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=MEDVE_SNN_ACTION_QUIET,.motion=MEDVE_COMP_NONE}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_LOOK && companion_motion_at==uptime_ms());
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_STARTLE,.speech="Ого!"}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_STARTLE && old_sy==850 &&
           old_sx==1100 && old_pose==MEDVE_ZOO_ART_SURPRISED);
    const int startle_y=old_y;
    mock_us+=UINT64_C(477000);tick(NULL);
    assert(old_y==startle_y-26 && old_sy>1000);
    mock_us+=UINT64_C(1052000);tick(NULL);
    assert(old_pose==MEDVE_ZOO_ART_SURPRISED && old_sy==1000);
    mock_us+=1000;tick(NULL);
    assert(old_pose==MEDVE_ZOO_ART_IDLE && old_sx==1000 && !strcmp(feedback,"Ого!"));
    reaction_until=0;
    brain_result=(medve_zoo_companion_result_t){.timestamp=uptime_ms(),.ok=true,
        .cue={.started=true,.action=3,.motion=MEDVE_COMP_APPROACH,.speech="Погладь|меня!"}};
    has_result=true;tick(NULL);
    assert(companion_motion==MEDVE_VIDA_CUE_APPROACH && old_sy==1000 && !old_approach_breath);
    const int approach_y=old_y;
    mock_us+=UINT64_C(1600000);tick(NULL);
    assert(old_y==approach_y+20 && old_sx==1800 && old_sy==1800 && !old_approach_breath);
    assert(!strcmp(feedback,"Погладь меня!"));
    mock_us+=1000;tick(NULL);
    assert(old_approach_breath);
    mock_us+=894000;tick(NULL);
    assert(old_approach_breath);
    mock_us+=1000;tick(NULL);
    assert(!old_approach_breath);
    mock_us+=704000;tick(NULL);
    assert(old_sx==1000 && old_sy==1000 && old_y==approach_y);
    tap(ACT_BACK);
    assert(!companion_running);
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK&&!controls[ACT_MODE]->hidden);
    if (sleeping()) tap(ACT_BED);
    tap(ACT_MODE);assert(brain_starts==3&&companion_running&&!strcmp(last_brain_actor,p->id));
    tap(ACT_MODE);assert(brain_starts==3&&!companion_running);
    assert(!controls[ACT_EXPLORE]->disabled);
    if (sleeping()) tap(ACT_BED);
    assert(!sleeping());
    const double feed_before=active->care.satiety;
    tap(ACT_EXPLORE);
    assert(roaming && !strcmp(roam_label->text,"К зверю") && controls[ACT_FEED]->hidden);
    tap(ACT_FEED);assert(active->care.satiety==feed_before);
    lv_event_t finger={.code=LV_EVENT_PRESSED};
    input.point=(lv_point_t){.x=200,.y=80};
    roam_contact(&finger);
    for (int i=0;i<20;++i) { mock_us+=80000;tick(NULL); }
    assert(active->roam.offset>64 && active->roam.coins>=1);
    finger.code=LV_EVENT_RELEASED;roam_contact(&finger);
    const int32_t offset=active->roam.offset;
    finger.code=LV_EVENT_PRESSED;roam_contact(&finger);
    finger.code=LV_EVENT_RELEASED;roam_contact(&finger);
    mock_us+=350000;tick(NULL);
    assert(active->roam.jump_at==uptime_ms() && active->roam.offset==offset);
    assert(zoo_sound_bits==MEDVE_EXPLORE_JUMP);
    const unsigned sound_count=zoo_sound_count;
    const int32_t coins=active->roam.coins;
    active->roam.offset=active->roam.world[0]-110; /* exact arrival with the next gesture */
    finger.code=LV_EVENT_PRESSED;roam_contact(&finger);
    finger.code=LV_EVENT_RELEASED;roam_contact(&finger);
    mock_us+=350000;tick(NULL);
    assert(zoo_sound_count==sound_count+1);
    assert(zoo_sound_bits==(MEDVE_EXPLORE_JUMP|MEDVE_EXPLORE_COIN));
    assert(active->roam.coins==coins+1);
    assert(strstr(message->text,"Монеты")!=NULL);
    tap(ACT_BACK);
    assert(!roaming && visible==page && !controls[ACT_FEED]->hidden);
    tap(ACT_BACK);assert(visible==&home);
    assert(medve_zoo_ui_create(true,true));
    medve_zoo_ui_open();
    assert(visible==zoo_list_page);
    assert(sizeof animal_portraits / sizeof animal_portraits[0]==medve_zoo_count());
    for (size_t i=0;i<medve_zoo_count();++i) {
        const medve_zoo_pet_t *pet=medve_zoo_at(i);
        lv_obj_t *row=animal_caption[i]->parent;
        lv_obj_t *picture=lv_obj_get_child(row,0);
        const lv_image_dsc_t *src=picture->image_src;
        assert(row->w==204 && row->h==39 && !row->press_lock);
        assert(row->events[0].ctx==pet && row->events[0].call==choose_animal);
        assert(!picture->events[0].call && !animal_caption[i]->events[0].call);
        assert(src==&animal_portraits[i] && src->header.magic==LV_IMAGE_HEADER_MAGIC);
        assert(src->header.w==28 && src->header.h==28 && src->header.stride==56);
        assert(src->data==(const uint8_t *)medve_zoo_art_portrait(pet->id) && src->data_size==1568);
        assert(!strcmp(animal_caption[i]->text,pet->name_ru));
    }
    fault_actor="cachorro";
    update_brain_warnings(NULL);
    assert(strstr(animal_caption[index_of("cachorro")]->text,"*"));
    assert(!strstr(animal_caption[index_of("capi")]->text,"*"));
    assert(strstr(zoo_heading->text,"сбой"));
    fault_actor=NULL;update_brain_warnings(NULL);
    assert(!strstr(animal_caption[index_of("cachorro")]->text,"*"));

    open_clock(NULL);
    assert(visible==clock_page && !time_applied);
    assert(!strcmp(clock_fields[2]->text,"29") && !strcmp(clock_fields[5]->text,"UTC+03:00"));
    lv_event_t eclock={.user_data=&clock_adjustments[0][1]};
    adjust_clock(&eclock);
    assert(clock_draft.year==2029 && clock_draft.day==28 && !time_applied);
    back_to_list(NULL);
    assert(!time_applied && visible==zoo_list_page);
    open_clock(NULL);
    assert(clock_draft.year==2028 && clock_draft.day==29);
    eclock.user_data=&clock_adjustments[4][1];adjust_clock(&eclock);
    eclock.user_data=&clock_adjustments[5][0];adjust_clock(&eclock);
    assert(clock_draft.minute==0 && !strcmp(clock_fields[5]->text,"UTC+02:45"));
    apply_clock(NULL);
    assert(visible==zoo_list_page && time_applied==1 && applied.utc_offset_min==165);
    lv_event_t choice={.user_data=(void *)medve_zoo_at(index_of("pip"))};
    fire(animal_caption[index_of("pip")]->parent,LV_EVENT_CLICKED);
    fire(animal_caption[index_of("ryska")]->parent,LV_EVENT_CLICKED);
    assert(pip_routes==1 && ryska_routes==1);
    /* Cold boot without a clock: no mutation even after repeated UI
     * attempts and elapsed uptime. After setting it, recover once from UTC. */
    memset(&residents[0],0,sizeof residents[0]);
    assert(saved[0] && medve_zoo_epoch_usable(UINT64_C(1796716800)));
    mock_set_saved_epoch(0,UINT64_C(1796716800));
    const double guard_age=saved_life[0].age_minutes;
    const size_t guard_writes=write_count;
    mock_wall=(medve_zoo_wall_clock_t){0};
    choice.user_data=(void *)p;
    choose_animal(&choice);
    assert(visible==zoo_detail_page && strstr(detail_status->text,"Часы") && !active);
    back_to_list(NULL);
    mock_us+=UINT64_C(120000000);
    choose_animal(&choice);
    assert(visible==zoo_detail_page && !residents[0].initialized && !active);
    assert(write_count==guard_writes && saved_time[0]==UINT64_C(1796716800) &&
           saved_life[0].age_minutes==guard_age);
    back_to_list(NULL);
    open_clock(NULL);
    apply_clock(NULL);
    mock_wall=(medve_zoo_wall_clock_t){.epoch=UINT64_C(1796716980),.hour=18,.minute=3,
                                    .phase=MEDVE_ZOO_CLOCK_DAY};
    choose_animal(&choice);
    assert(visible==page && active->life.age_minutes==guard_age+3 && write_count==guard_writes+1);
    tap(ACT_BACK);
    assert(saved_time[0]==mock_wall.epoch);
    choose_animal(&choice);
    assert(visible==page && active->life.age_minutes==guard_age+3 && write_count==guard_writes+1);
    tap(ACT_BACK);
    /* An untimed older save is still playable after a cold start. */
    memset(&residents[0],0,sizeof residents[0]);
    mock_set_saved_epoch(0,0);
    mock_wall=(medve_zoo_wall_clock_t){0};
    choose_animal(&choice);
    assert(visible==page && active->life.age_minutes==guard_age+3 && write_count==guard_writes+1);
    tap(ACT_BACK);
    mock_wall.epoch=UINT64_C(1796716980);
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK);
    if(sleeping())tap(ACT_BED);
    tap(ACT_MODE);
    assert(companion_running);
    assert(controls[ACT_WALK]->x+controls[ACT_WALK]->w<=controls[ACT_EXPLORE]->x &&
           controls[ACT_EXPLORE]->x+controls[ACT_EXPLORE]->w<=controls[ACT_MODE]->x &&
           controls[ACT_MODE]->x+controls[ACT_MODE]->w<=controls[ACT_BED]->x);
    lv_area_t region;lv_obj_get_coords(canvas,&region);
    lv_point_t body={0};
    for(int y=0;y<H&&!body.y;++y)for(int x=0;x<W;++x)
        if(medve_zoo_art_hit_scaled(actor->id,medve_zoo_life_stage(&active->life),
            (medve_zoo_art_pose_t)old_pose,old_x,old_y,old_flip,x,y,old_sx,old_sy)) {
            body=(lv_point_t){region.x1+x,region.y1+y};break;
        }
    assert(body.y);
    const unsigned start_events=brain_events;
    lv_event_t te={.code=LV_EVENT_PRESSED};
    input.point=body;teach_canvas(&te);
    tap(ACT_TOUCH);assert(brain_events==start_events); /* LVGL CLICKED can occur first */
    mock_us+=900000;
    te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(last_event==MEDVE_EVENT_ESTRELA&&brain_events==start_events+1 &&
           companion_motion==MEDVE_VIDA_CUE_PARTY);
    tap(ACT_TOUCH);assert(brain_events==start_events+1); /* no second reward after release */
    input.point=(lv_point_t){region.x1+1,region.y1+1};
    te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    mock_us+=899000;te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(last_event==MEDVE_EVENT_TOQUE&&brain_events==start_events+2);
    te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    mock_us+=900000;te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(last_event==MEDVE_EVENT_SHH&&brain_events==start_events+3);
    assert(companion_motion==MEDVE_VIDA_CUE_HIDE);
    tick(NULL);assert(old_hole && old_dirt_at==0 && !old_submerged);
    mock_us+=1200000;tick(NULL);
    assert(old_hole && old_submerged && old_dirt_at<0 && old_y>FEET);
    mock_us+=3401000;tick(NULL);
    assert(!old_hole && !old_submerged);
    te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    ++input.point.y;input.point.x+=5;te.code=LV_EVENT_PRESSING;teach_canvas(&te);
    te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(brain_events==start_events+3);
    input.point=body;te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    te.code=LV_EVENT_PRESS_LOST;teach_canvas(&te);
    te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(brain_events==start_events+3);
    input.point=body;te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    const double happy=active->care.happiness;
    mock_us+=100000;te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(last_event==MEDVE_EVENT_CARINHO&&brain_events==start_events+4);
    assert(active->care.happiness==(happy>97?100:happy+3));
    tap(ACT_TOUCH);assert(brain_events==start_events+4);
    input.point=body;te.code=LV_EVENT_PRESSED;teach_canvas(&te);
    assert(canvas->press_lock);
    input.point.y-=20;te.code=LV_EVENT_PRESSING;teach_canvas(&te);
    assert(brain_carries==1&&brain_events==start_events+4&&carry.phase==MEDVE_CARRY_HELD);
    teach_canvas(&te);assert(brain_carries==1&&brain_events==start_events+4);
    mock_us+=100000;tick(NULL);assert(old_sy==1070);
    te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    assert(!canvas->press_lock && carry.phase==MEDVE_CARRY_FALL && brain_events==start_events+4);
    mock_us+=50000;tick(NULL);assert(old_sy==1050);
    mock_us+=400000;tick(NULL);assert(carry.phase==MEDVE_CARRY_LAND && old_sy==820);
    mock_us+=700000;tick(NULL);assert(carry.phase==MEDVE_CARRY_IDLE);
    tap(ACT_BACK);assert(!companion_running);
    unsigned companion_count=0;
    mock_wall.epoch=UINT64_C(1796716980);
    for (size_t i=0;i<medve_zoo_count();++i) {
        const medve_zoo_pet_t *entry=medve_zoo_at(i);
        if (entry->playable) continue;
        assert(medve_zoo_game_open(entry,&home)==MEDVE_ZOO_OPEN_OK);
        if (sleeping()) tap(ACT_BED);
        assert(!controls[ACT_MODE]->hidden && !companion_running);
        tap(ACT_MODE);
        assert(companion_running && !strcmp(last_brain_actor,entry->id));
        ++companion_count;
        tap(ACT_BACK);
        assert(!companion_running);
    }
    assert(companion_count==12);
    assert(brain_diag_at<0 && brain_panel->hidden && controls[ACT_BRAIN_DIAG]->hidden);
    assert(medve_zoo_game_open(p,&home)==MEDVE_ZOO_OPEN_OK);
    if(sleeping())tap(ACT_BED);
    tap(ACT_MODE);
    assert(companion_running && zoo_drawer.leave && zoo_drawer.scene_changed);
    assert(controls[ACT_BACK]->x+controls[ACT_BACK]->w<=202);
    lv_obj_get_coords(canvas,&region);
    te.code=LV_EVENT_PRESSED;
    input.point=(lv_point_t){region.x1+1,region.y1+1};
    teach_canvas(&te);assert(teach_contact.down);
    const unsigned before_overlay_events=brain_events;
    const size_t before_overlay_paints=invalidations;
    zoo_drawer.open=true;
    mock_us+=1000000;tick(NULL);
    assert(!teach_contact.down && invalidations==before_overlay_paints);
    te.code=LV_EVENT_RELEASED;teach_canvas(&te);
    tap(ACT_FEED);assert(brain_events==before_overlay_events);
    medve_scene_set(MEDVE_SCENE_TWILIGHT);
    zoo_drawer.scene_changed(zoo_drawer.leave_ctx);
    assert(zoo_scene(false)==MEDVE_SCENE_TWILIGHT && zoo_scene(true)==MEDVE_SCENE_NIGHT);
    medve_game_drawer_reset(&zoo_drawer);tick(NULL);
    assert(companion_running && invalidations>before_overlay_paints);
    tap(ACT_EXPLORE);
    assert(roaming && !companion_running);
    active->roam.taps[0]=1;active->roam.last_tap=uptime_ms();
    zoo_drawer.open=true;
    mock_us+=1000000;tick(NULL);
    assert(active->roam.last_tap==-1 && !active->roam.taps[0]);
    zoo_drawer.leave(zoo_drawer.leave_ctx);
    assert(!active && !roaming && !companion_running);
    medve_game_drawer_reset(&zoo_drawer);
    assert(medve_zoo_game_open(dog,&home)==MEDVE_ZOO_OPEN_OK&&!roaming&&!zoo_scene_override);
    assert(!controls[ACT_FEED]->hidden && !strcmp(roam_label->text,"Гуляшки"));
    /* Ordinary care keeps its click action, but drag is exclusive and
     * does not send a Companion sensor signal in a disabled mode. */
    assert(!companion_running);
    if(sleeping())tap(ACT_BED);
    active->care.happiness=60;
    const unsigned prior_carries=brain_carries, prior_brain=brain_events;
    for(unsigned attempt=0;attempt<2;++attempt) {
        body=(lv_point_t){0};
        lv_obj_get_coords(canvas,&region);
        for(int y=0;y<H&&!body.y;++y)for(int x=0;x<W;++x)
            if(medve_zoo_art_hit_scaled(actor->id,medve_zoo_life_stage(&active->life),
                (medve_zoo_art_pose_t)old_pose,old_x,old_y,old_flip,x,y,old_sx,old_sy)) {
                body=(lv_point_t){region.x1+x,region.y1+y};break;
            }
        assert(body.y);
        input.point=body;te.code=LV_EVENT_PRESSED;teach_canvas(&te);
        if(attempt) {
            input.point.y-=20;te.code=LV_EVENT_PRESSING;teach_canvas(&te);
            assert(carry.phase==MEDVE_CARRY_HELD && teach_suppress_click);
        }
        te.code=LV_EVENT_RELEASED;teach_canvas(&te);
        tap(ACT_TOUCH);
        assert(active->care.happiness==63 && brain_carries==prior_carries && brain_events==prior_brain);
    }

    tap(ACT_BACK);

    const size_t saved_before_games=write_count;
    medve_arcade_open(&home);
    lv_obj_t *const games=visible;
    assert(games!=&home && arcade_tick);
    fire(button_text(games,"Лови звёзды"),LV_EVENT_CLICKED);
    lv_obj_t *const playing=visible;
    lv_obj_t *arena=child_width(playing,240);
    lv_obj_t *marker=child_width(arena,20);
    assert(marker && arena->press_lock);
    input.point=(lv_point_t){.x=marker->x+10,.y=marker->y+10};
    fire(arena,LV_EVENT_PRESSED);
    fire(arena,LV_EVENT_RELEASED);
    lv_obj_t *score_label=lv_obj_get_child(arena,2);
    assert(score_label&&!strcmp(score_label->text,"Очки: 1"));
    fire(button_text(playing,"Заново"),LV_EVENT_CLICKED);
    assert(!strcmp(score_label->text,"Очки: 0"));
    fire(button_text(playing,"Назад"),LV_EVENT_CLICKED);
    assert(visible==games);
    fire(button_text(games,"Ловкие лапы"),LV_EVENT_CLICKED);
    assert(visible==playing && child_width(arena,26)==marker);
    mock_us+=UINT64_C(3501000);arcade_tick(NULL);assert(marker->y+13>=65);
    fire(button_text(playing,"Назад"),LV_EVENT_CLICKED);
    fire(button_text(games,"Назад"),LV_EVENT_CLICKED);
    assert(visible==&home && write_count==saved_before_games);
    medve_arcade_open(&home);
    fire(button_text(games,"Гуляшки: выбрать зверя"),LV_EVENT_CLICKED);
    assert(visible==zoo_list_page && write_count==saved_before_games);

    /* Full roster is non-destructive. Reuse an empty fixture to exercise
     * real picker, egg controls, both crash boundaries and working clock. */
    lv_obj_t *list=animal_caption[0]->parent->parent;
    lv_obj_t *surprise_button=button_text(list,"Сюрприз");
    assert(surprise_button);
    fire(surprise_button,LV_EVENT_CLICKED);
    assert(visible==zoo_detail_page && strstr(detail_status->text,"Нет свободных") &&
           write_count==saved_before_games && !surprises_created);
    const size_t surprise_idx=index_of("fennec"), blocked_idx=index_of("bjorni");
    const size_t ram_idx=index_of("polvo"), neighbor=index_of("cachorro");
    uint8_t prior_pet[MEDVE_ZOO_TIMED_WIRE_BYTES];
    memcpy(prior_pet,persisted[neighbor],sizeof prior_pet);
    saved[surprise_idx]=saved[blocked_idx]=saved[ram_idx]=false;
    blocked_brain[blocked_idx]=true;
    memset(&residents[surprise_idx],0,sizeof residents[surprise_idx]);
    memset(&residents[blocked_idx],0,sizeof residents[blocked_idx]);
    assert(residents[ram_idx].initialized);
    back_to_list(NULL);
    mock_wall=(medve_zoo_wall_clock_t){.epoch=UINT64_C(1796716800),.hour=17};
    fire(surprise_button,LV_EVENT_CLICKED);
    assert(active==&residents[surprise_idx] && surprise_hidden && !strcmp(title->text,"Сюрприз"));
    assert(surprises_created==1 && !strcmp(surprise_marker,"fennec") && old_stage==MEDVE_ZOO_LIFE_EGG);
    lv_obj_get_coords(canvas,&region);
    input.point=(lv_point_t){region.x1+DEFAULT_X,region.y1+FEET-10};
    tap(ACT_TOUCH);
    const double egg_age=active->life.age_minutes;
    assert(egg_age>0);
    tap(ACT_BACK);
    assert(saved[surprise_idx] && saved_time[surprise_idx]==0);
    memset(&residents[surprise_idx],0,sizeof residents[surprise_idx]); /* cold boot */
    mock_wall=(medve_zoo_wall_clock_t){0};
    assert(medve_zoo_game_open(medve_zoo_at(surprise_idx),&home)==MEDVE_ZOO_OPEN_SURPRISE_PENDING);
    assert(medve_zoo_game_open(medve_zoo_at(blocked_idx),&home)==MEDVE_ZOO_OPEN_SURPRISE_PENDING);
    fire(surprise_button,LV_EVENT_CLICKED);
    assert(surprise_hidden && active->life.age_minutes==egg_age && surprises_created==1);
    fail_save=true;
    for (unsigned j=0;j<30 && medve_zoo_life_stage(&active->life)==MEDVE_ZOO_LIFE_EGG;++j)
        tap(ACT_TOUCH);
    assert(medve_zoo_life_stage(&active->life)==MEDVE_ZOO_LIFE_JUVENILE);
    assert(surprise_hidden && old_stage==MEDVE_ZOO_LIFE_EGG && !strcmp(title->text,"Сюрприз"));
    assert(medve_zoo_life_stage(&saved_life[surprise_idx])==MEDVE_ZOO_LIFE_EGG);
    fail_save=false;
    fail_surprise_finish=true;
    mock_us+=11000000;tick(NULL);
    assert(medve_zoo_life_stage(&saved_life[surprise_idx])==MEDVE_ZOO_LIFE_JUVENILE && surprise_hidden);
    tap(ACT_BACK);
    memset(&residents[surprise_idx],0,sizeof residents[surprise_idx]); /* after juvenile commit, before clearing marker */
    assert(medve_zoo_game_open(medve_zoo_at(surprise_idx),&home)==MEDVE_ZOO_OPEN_SURPRISE_PENDING);
    fail_surprise_finish=false;
    fire(surprise_button,LV_EVENT_CLICKED);
    assert(!surprise_hidden && !surprise_marker[0] && old_stage==MEDVE_ZOO_LIFE_JUVENILE);
    assert(!strcmp(title->text,medve_zoo_at(surprise_idx)->name_ru) && surprises_created==1);
    assert(!memcmp(prior_pet,persisted[neighbor],sizeof prior_pet));
    tap(ACT_BACK);
    puts("Surprise picker: stable cold restart, blocked direct reveal, both writes gated, other save unchanged");

    free(pixels);
    puts("Zoo UI host: 12 hatch/care/save routes, all five life stages, cold resume, date setup and failed rebirth; 2 dedicated routes unchanged");
    return 0;
}
