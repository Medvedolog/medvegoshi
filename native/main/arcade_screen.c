#include "arcade_screen.h"
#include "arcade.h"
#include "esp_timer.h"
#include "esp_random.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "touch_layout.h"
enum { LOGICAL_W=240, LOGICAL_H=264 };
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
enum { FIELD_W=344, FIELD_H=363, FIELD_X=12, FIELD_Y=8 };
#else
enum { FIELD_W=LOGICAL_W, FIELD_H=LOGICAL_H, FIELD_X=0, FIELD_Y=0 };
#endif
extern void medve_zoo_ui_open(void);
static lv_obj_t *home_page,*list_page,*play_page,*field,*target,*score,*title;
static medve_arcade_t state;
static const medve_arcade_game_t choices[]={MEDVE_ARCADE_STARS,MEDVE_ARCADE_PAWS};
static const char *names[]={"Лови звёзды","Ловкие лапы"};
static int64_t ms(void){return esp_timer_get_time()/1000;}
static uint8_t rand8(void *ctx){(void)ctx;return (uint8_t)esp_random();}
static lv_obj_t *page(void)
{
    lv_obj_t *p=lv_obj_create(NULL);
    lv_obj_set_style_pad_all(p,0,0);
    lv_obj_set_style_border_width(p,0,0);
    lv_obj_set_style_bg_color(p,lv_color_hex(0x111827),0);
    lv_obj_set_style_text_color(p,lv_color_hex(0xf8fafc),0);
    lv_obj_remove_flag(p,LV_OBJ_FLAG_SCROLLABLE);
    return p;
}
static lv_obj_t *label(lv_obj_t *p,const char *s,int x,int y,int w)
{
    lv_obj_t *o=lv_label_create(p);
    lv_obj_set_style_text_font(o,MEDVE_TOUCH_FONT,0);
    lv_obj_set_style_text_align(o,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_width(o,w);
    lv_obj_set_pos(o,x,y);
    lv_label_set_text(o,s);
    return o;
}
static void button(lv_obj_t *p,const char *s,int x,int y,int w,int h,lv_event_cb_t cb,void *arg)
{
    lv_obj_t *o=lv_button_create(p);
    lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    lv_obj_set_style_bg_color(o,lv_color_hex(0x0f766e),0);
    lv_obj_t *t=label(o,s,0,0,w-8);
    medve_touch_caption(o,t,w);
    lv_obj_center(t);
    lv_obj_add_event_cb(o,cb,LV_EVENT_CLICKED,arg);
}
static void render(void)
{
    const int half=state.game==MEDVE_ARCADE_STARS?10:13;
    lv_obj_set_pos(target,(state.x-half)*FIELD_W/LOGICAL_W,
                          (state.y-half)*FIELD_H/LOGICAL_H);
    char s[44];
    snprintf(s,sizeof s,"Очки: %" PRIu32,state.points);
    if(strcmp(lv_label_get_text(score),s))lv_label_set_text(score,s);
}
static void tick(lv_timer_t *timer)
{
    (void)timer;
    if(lv_screen_active()==play_page && medve_arcade_frame(&state,ms(),rand8,NULL))render();
}
static void contact(lv_event_t *event)
{
    if(lv_screen_active()!=play_page || !state.running)return;
    const lv_event_code_t code=lv_event_get_code(event);
    const int64_t now=ms();
    if(code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST) {
        (void)medve_arcade_contact(&state,now,false,0,0,rand8,NULL);
        return;
    }
    lv_indev_t *input=lv_indev_active();
    if(!input || code!=LV_EVENT_PRESSED)return;
    lv_area_t region;lv_point_t p;
    lv_obj_get_coords(field,&region);lv_indev_get_point(input,&p);
    const int x=p.x-region.x1,y=p.y-region.y1;
    if(x<0 || x>=FIELD_W || y<0 || y>=FIELD_H)return;
    const bool frame=medve_arcade_frame(&state,now,rand8,NULL);
    const bool hit=medve_arcade_contact(&state,now,true,x*LOGICAL_W/FIELD_W,y*LOGICAL_H/FIELD_H,rand8,NULL);
    if(frame || hit)render();
}
static void start(medve_arcade_game_t game)
{
    if(!medve_arcade_start(&state,game,ms(),rand8,NULL))return;
    const int size=game==MEDVE_ARCADE_STARS?20:26;
    lv_obj_set_size(target,size*FIELD_W/LOGICAL_W,size*FIELD_H/LOGICAL_H);
    lv_obj_set_style_bg_color(target,lv_color_hex(game==MEDVE_ARCADE_STARS?0xf28c5a:0x65d49a),0);
    lv_label_set_text(title,names[game]);
    render();
    lv_screen_load(play_page);
}
static void choose(lv_event_t *event)
{
    const medve_arcade_game_t *g=lv_event_get_user_data(event);
    if(g)start(*g);
}
static void restart(lv_event_t *event)
{ (void)event;if(state.running)start(state.game); }
static void to_list(lv_event_t *event)
{ (void)event;medve_arcade_stop(&state);lv_screen_load(list_page); }
static void to_home(lv_event_t *event)
{ (void)event;medve_arcade_stop(&state);lv_screen_load(home_page); }
static void to_zoo(lv_event_t *event)
{ (void)event;medve_arcade_stop(&state);medve_zoo_ui_open(); }

static void create(void)
{
    list_page=page();
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    (void)label(list_page,"Игры",12,15,344);
    button(list_page,names[0],12,57,344,72,choose,(void *)&choices[0]);
    button(list_page,names[1],12,139,344,72,choose,(void *)&choices[1]);
    button(list_page,"Гуляшки: выбрать зверя",12,221,344,72,to_zoo,NULL);
    button(list_page,"Назад",12,376,344,64,to_home,NULL);
#else
    (void)label(list_page,"Игры",8,15,224);
    button(list_page,names[0],14,58,212,44,choose,(void *)&choices[0]);
    button(list_page,names[1],14,113,212,44,choose,(void *)&choices[1]);
    button(list_page,"Гуляшки: выбрать зверя",14,168,212,44,to_zoo,NULL);
    button(list_page,"Назад",14,269,212,42,to_home,NULL);
#endif
    play_page=page();
    field=lv_obj_create(play_page);
    lv_obj_set_pos(field,FIELD_X,FIELD_Y);lv_obj_set_size(field,FIELD_W,FIELD_H);
    lv_obj_set_style_pad_all(field,0,0);lv_obj_set_style_border_width(field,0,0);
    lv_obj_set_style_radius(field,0,0);
    lv_obj_set_style_bg_color(field,lv_color_hex(0x263552),0);
    lv_obj_remove_flag(field,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(field,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(field,contact,LV_EVENT_PRESSED,NULL);
    lv_obj_add_event_cb(field,contact,LV_EVENT_RELEASED,NULL);
    lv_obj_add_event_cb(field,contact,LV_EVENT_PRESS_LOST,NULL);
    target=lv_obj_create(field);
    lv_obj_set_style_border_width(target,0,0);
    lv_obj_set_style_radius(target,3,0);
    lv_obj_remove_flag(target,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    title=label(field,"",6,4,FIELD_W-12);score=label(field,"",6,32,FIELD_W-12);
    button(play_page,"Назад",12,380,166,62,to_list,NULL);
    button(play_page,"Заново",190,380,166,62,restart,NULL);
#else
    title=label(field,"",6,4,228);score=label(field,"",6,25,228);
    button(play_page,"Назад",8,273,102,38,to_list,NULL);
    button(play_page,"Заново",126,273,106,38,restart,NULL);
#endif
    (void)lv_timer_create(tick,20,NULL);
}
void medve_arcade_open(lv_obj_t *home)
{
    if(!home)return;
    home_page=home;
    if(!list_page)create();
    medve_arcade_stop(&state);
    lv_screen_load(list_page);
}
