/* Compile the real adult Zoo controller with LVGL/clock/NVS test doubles.
 * This is a wiring and identity test, not a simulator of the physical panel. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/zoo_game_screen.c"

const lv_font_t medve_ru_font={0};
static lv_obj_t objects[32], *visible;
static size_t objects_used, write_count, invalidations, allocations;
static int64_t mock_us;
static lv_indev_t input;
static lv_obj_t *make(lv_obj_t *parent)
{
    assert(objects_used<sizeof objects/sizeof objects[0]);
    lv_obj_t *obj=&objects[objects_used++];
    obj->parent=parent;
    return obj;
}
lv_obj_t *lv_obj_create(lv_obj_t *p) { return make(p); }
lv_obj_t *lv_label_create(lv_obj_t *p) { return make(p); }
lv_obj_t *lv_button_create(lv_obj_t *p) { return make(p); }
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
STUB3(lv_obj_set_size,lv_obj_t *,int,int)
STUB2(lv_obj_set_width,lv_obj_t *,int)
STUB2(lv_obj_remove_flag,lv_obj_t *,int)
STUB2(lv_obj_add_flag,lv_obj_t *,int)
STUB1(lv_obj_center,lv_obj_t *)
void lv_obj_set_pos(lv_obj_t *o,int x,int y){o->x=x;o->y=y;}
void lv_obj_add_event_cb(lv_obj_t *o,lv_event_cb_t cb,int kind,void *arg)
{ assert(o&&cb&&kind==LV_EVENT_CLICKED&&arg); }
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
lv_timer_t *lv_timer_create(lv_timer_cb_t cb,uint32_t period,void *ctx)
{ static lv_timer_t timer;assert(cb&&period==80&&!ctx);return &timer; }
lv_indev_t *lv_indev_active(void){return &input;}
void lv_indev_get_point(const lv_indev_t *i,lv_point_t *point){*point=i->point;}
void *lv_event_get_user_data(lv_event_t *e){return e->user_data;}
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
medve_zoo_save_status_t medve_zoo_nvs_load_status(const char *id,medve_zoo_care_t *out)
{
    size_t i=index_of(id);
    if (!saved[i]) return MEDVE_ZOO_SAVE_EMPTY;
    *out=stored[i];return MEDVE_ZOO_SAVE_VALID;
}
bool medve_zoo_nvs_save(const char *id,const medve_zoo_care_t *state)
{
    size_t i=index_of(id);assert(!medve_zoo_at(i)->playable);
    stored[i]=*state;saved[i]=true;++write_count;return true;
}
static void tap(action_t action)
{
    lv_event_t e={.user_data=&action_args[action]};
    clicked(&e);
}
int main(void)
{
    lv_obj_t home={0};
    unsigned adult=0, dedicated=0;
    for(size_t i=0;i<medve_zoo_count();++i){
        const medve_zoo_pet_t *p=medve_zoo_at(i);
        if (p->playable) { assert(!medve_zoo_game_open(p,&home));++dedicated;continue; }
        ++adult;mock_us+=5000000;
        assert(medve_zoo_game_open(p,&home)&&visible==page&&active==&residents[i]);
        assert(!strcmp(title->text,p->name_ru)&&active->care.satiety==80);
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
        assert(medve_zoo_game_open(p,&home)&&active->care.asleep);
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
    }
    assert(adult==12&&dedicated==2&&allocations==1&&write_count==24&&invalidations>adult);
    free(pixels);
    puts("Zoo UI host: all 12 shared screens, isolated care and saves, plus 2 dedicated routes");
    return 0;
}
