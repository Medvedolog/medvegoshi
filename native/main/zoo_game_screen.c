/* Adult Zoo, independent from the dedicated Pip and Ryska profiles.
 * Original rasterized art, source care math and first Vida movements.
 * No RTC, neural side effects or legacy-save migration. */
#include "zoo_game_screen.h"
#include "game_scene.h"
#include "vida_walk_sleep.h"
#include "zoo_art.h"
#include "zoo_care.h"
#include "zoo_nvs.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <stdio.h>
#include <string.h>

extern const lv_font_t medve_ru_font;
enum { W = 240, H = 116, FEET = 104, DEFAULT_X = 120 };
typedef enum { ACT_FEED, ACT_AFFECTION, ACT_BATH, ACT_MEDICINE,
               ACT_WALK, ACT_BED, ACT_TOUCH, ACT_BACK, ACT_COUNT } action_t;

typedef struct {
    medve_zoo_care_t care;
    medve_vida_state_t vida;
    uint32_t rng;
    int64_t next_minute, last_saved, action_due, retry_after;
    medve_zoo_save_status_t loaded;
    bool initialized, manual_sleep, dirty, failed;
} resident_t;

static resident_t residents[MEDVE_ZOO_PET_COUNT];
static resident_t *active;
static const medve_zoo_pet_t *actor;
static lv_obj_t *page, *return_page, *canvas, *title, *message, *stats, *bed_label;
static uint16_t *pixels;
static medve_zoo_art_pose_t reaction;
static int64_t reaction_until;
static const char *feedback;
static char stats_shown[120];
static bool bed_shown;
static int old_x, old_y, old_pose, old_scene;
static bool old_flip;
static action_t action_args[ACT_COUNT] = {
    ACT_FEED, ACT_AFFECTION, ACT_BATH, ACT_MEDICINE,
    ACT_WALK, ACT_BED, ACT_TOUCH, ACT_BACK,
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
    return active->manual_sleep || active->care.asleep || active->care.nap;
}
static void say(const char *text, medve_zoo_art_pose_t pose, int64_t until)
{
    feedback=text; reaction=pose; reaction_until=until;
}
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
    const bool flip=(frame->fields&MEDVE_VIDA_POSE_FLIP) && frame->flip<0;
    int x=(int)(frame->x+0.5), y=FEET+(int)frame->dy;
    if (x<44) x=44;
    if (x>W-45) x=W-45;
    const medve_scene_phase_t scene=medve_scene_current();
    if (x==old_x && y==old_y && (int)pose==old_pose &&
        old_flip==flip && old_scene==(int)scene) return;
    if (!medve_scene_render(pixels,W,H,scene,0)) return;
    if (!medve_zoo_art_blit(pixels,W,H,actor->id,pose,x,y,flip)) return;
    old_x=x; old_y=y; old_pose=pose; old_flip=flip; old_scene=(int)scene;
    lv_obj_invalidate(canvas);
}
static bool writable(void)
{
    return active->loaded==MEDVE_ZOO_SAVE_EMPTY || active->loaded==MEDVE_ZOO_SAVE_VALID;
}
static void checkpoint(int64_t now,bool force)
{
    if (!active->dirty || !writable()) return;
    if (!force && (now<active->retry_after ||
        !((active->action_due && now>=active->action_due) ||
            now-active->last_saved>=300000))) return;
    if (medve_zoo_nvs_save(actor->id,&active->care)) {
        active->loaded=MEDVE_ZOO_SAVE_VALID;
        active->dirty=active->failed=false;
        active->last_saved=now;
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
static void update_labels(const medve_vida_frame_t *frame, int64_t now)
{
    char buf[120];
    snprintf(buf,sizeof(buf),"Сытость %d   Радость %d\nЭнергия %d   Здоровье %d",
             (int)active->care.satiety,(int)active->care.happiness,
             (int)active->care.energy,(int)active->care.health);
    if (strcmp(stats_shown,buf)!=0) {
        strcpy(stats_shown,buf);
        lv_label_set_text(stats,buf);
    }
    const char *save_status=active->loaded==MEDVE_ZOO_SAVE_INVALID ? "Ошибка данных" :
        !writable() ? "Без сохранений" : active->failed ? "Ошибка записи" :
        active->dirty ? "Не сохранено" :
        active->loaded==MEDVE_ZOO_SAVE_VALID ? "Сохранено" : "Новый питомец";
    const char *line=frame->say ? frame->say :
        (now<reaction_until && feedback ? feedback : save_status);
    const char *shown=lv_label_get_text(message);
    if (strcmp(shown,line)!=0) lv_label_set_text(message,line);
    const bool sleepy=sleeping();
    if (sleepy!=bed_shown) {
        bed_shown=sleepy;
        lv_label_set_text(bed_label,sleepy?"Будить":"Спать");
    }
}
static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (!active || lv_screen_active()!=page) return;
    const int64_t now=uptime_ms();
    if (now>=active->next_minute) {
        /* No fabricated calendar or overnight drift. Work only while open. */
        const unsigned cap=2;
        for (unsigned i=0; i<cap && now>=active->next_minute; ++i) {
            unsigned events=0;
            if (medve_zoo_care_tick_minute(&active->care,active->manual_sleep,false,
                                           unit,active,&events)) active->dirty=true;
            active->next_minute+=60000;
            if (events&MEDVE_ZOO_CARE_EVENT_SICK)
                say("Питомец приболел",MEDVE_ZOO_ART_SICK,now+2000);
        }
        if (now>=active->next_minute) active->next_minute=now+60000;
    }
    checkpoint(now,false);
    medve_vida_frame_t frame;
    medve_vida_random_t rng=vida_rng();
    if (!medve_vida_step(&active->vida,now,sleeping(),&rng,&frame)) return;
    paint(&frame,now);
    update_labels(&frame,now);
}

static void clicked(lv_event_t *event)
{
    if (!active) return;
    const action_t *arg=lv_event_get_user_data(event);
    if (!arg) return;
    if (*arg==ACT_BACK) {
        checkpoint(uptime_ms(),true);
        active=NULL;
        if (return_page) lv_screen_load(return_page);
        return;
    }
    const int64_t now=uptime_ms();
    if (*arg==ACT_BED) {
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
        else if (medve_vida_walk_start(&active->vida,now,false,&rng))
            say("Пойдём гулять!",MEDVE_ZOO_ART_HAPPY,now+1800);
    } else {
        if (*arg==ACT_TOUCH) {
            lv_indev_t *indev=lv_indev_active();
            if (!indev) return;
            lv_area_t region;
            lv_point_t point;
            lv_obj_get_coords(canvas,&region);
            lv_indev_get_point(indev,&point);
            if (!medve_zoo_art_hit(actor->id,(medve_zoo_art_pose_t)old_pose,
                                   old_x,old_y,old_flip,
                                   point.x-region.x1,point.y-region.y1)) return;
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
static lv_obj_t *button(const char *text,int x,int y,int w,int h,action_t action)
{
    lv_obj_t *b=lv_button_create(page);
    lv_obj_set_pos(b,x,y);
    lv_obj_set_size(b,w,h);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x0F766E),0);
    lv_obj_t *l=label(b,text,0,0,w-4);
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
    title=label(page,"",3,6,150);
    (void)button("Назад",161,2,74,30,ACT_BACK);
    canvas=lv_canvas_create(page);
    lv_obj_set_pos(canvas,0,34);
    lv_canvas_set_buffer(canvas,pixels,W,H,LV_COLOR_FORMAT_RGB565);
    lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas,clicked,LV_EVENT_CLICKED,&action_args[ACT_TOUCH]);
    message=label(page,"",3,152,234);
    stats=label(page,"",3,178,234);
    (void)button("Кормить",5,217,112,29,ACT_FEED);
    (void)button("Ласка",123,217,112,29,ACT_AFFECTION);
    (void)button("Купать",5,250,112,29,ACT_BATH);
    (void)button("Лечить",123,250,112,29,ACT_MEDICINE);
    (void)button("Гулять",5,283,112,29,ACT_WALK);
    bed_label=button("Спать",123,283,112,29,ACT_BED);
    (void)lv_timer_create(tick,80,NULL);
    return true;
}
bool medve_zoo_game_open(const medve_zoo_pet_t *animal,lv_obj_t *back)
{
    if (!animal || animal->playable || !medve_zoo_art_has(animal->id) || !back)
        return false;
    size_t i=0;
    while (i<medve_zoo_count() && medve_zoo_at(i)!=animal) ++i;
    if (i>=MEDVE_ZOO_PET_COUNT || (!page && !create())) return false;
    active=&residents[i];
    actor=animal;
    return_page=back;
    const int64_t now=uptime_ms();
    if (!active->initialized) {
        medve_zoo_care_init(&active->care);
        active->loaded=medve_zoo_nvs_load_status(actor->id,&active->care);
        active->manual_sleep=active->care.asleep&&!active->care.nap;
        active->last_saved=now;
        active->rng=UINT32_C(0xA341316C)^(uint32_t)(i+1);
        active->initialized=true;
    }
    (void)medve_vida_init(&active->vida,now,DEFAULT_X);
    if (sleeping()) (void)medve_vida_restore_sleep(&active->vida,now);
    active->next_minute=now+60000;
    stats_shown[0]='\0';
    reaction_until=0;
    old_pose=-1;
    bed_shown=!sleeping();
    lv_label_set_text(title,animal->name_ru);
    lv_screen_load(page);
    tick(NULL);
    return true;
}
