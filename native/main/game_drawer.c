/* ES3C28P top sheet: native recreation of desenho.py MENU_FUNDO=272.
 * Retains source tray palette, top pull gesture, "В игру", "Мои зверята",
 * and "Домой". Unported actions stay visibly disabled, never pretend
 * that native audio, Wi-Fi, accelerated clock or reset is working.
 *
 * The LVGL overlay is outside the animal canvas: moving it does NOT
 * force a pet/sky redraw. The game timers pause painting while open.
 */
#include "game_drawer.h"
#include "game_scene.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern const lv_font_t medve_ru_font;
extern void medve_ui_home(void);
extern void medve_zoo_ui_open(void);

enum { SHEET_HEIGHT = 272, WIDTH = 240, EDGE_Y = -272 };
enum { COLOR_TRAY = 0x342A36, COLOR_BUTTON = 0x56485C,
       COLOR_ACCENT = 0xF28C5A, COLOR_TEXT = 0xFFF0D7,
       COLOR_MUTED = 0xB09CB0 };

static void show_small_controls(medve_game_drawer_t *d, bool show)
{
    if (!d) return;
    if (show) {
        lv_obj_remove_flag(d->tab, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(d->edge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(d->scrim, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(d->tab, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(d->edge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(d->scrim, LV_OBJ_FLAG_HIDDEN);
    }
}
static void panel_y(void *var, int32_t value)
{
    lv_obj_set_y((lv_obj_t *)var, value);
}
static void animation_done(lv_anim_t *anim)
{
    medve_game_drawer_t *d = (medve_game_drawer_t *)lv_anim_get_user_data(anim);
    if (d && !d->open) show_small_controls(d, true);
}
static void slide_to(medve_game_drawer_t *d, int dest)
{
    if (!d || !d->panel) return;
    const int initial=lv_obj_get_y(d->panel);
    d->open = dest == 0;
    if (d->open) show_small_controls(d, false);
    if (initial == dest) {
        if (!d->open) show_small_controls(d, true);
        return;
    }
    lv_anim_delete(d->panel, panel_y);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, d->panel);
    lv_anim_set_exec_cb(&anim, panel_y);
    lv_anim_set_values(&anim, initial, dest);
    lv_anim_set_duration(&anim, 190);
    lv_anim_set_user_data(&anim, d);
    lv_anim_set_completed_cb(&anim, animation_done);
    lv_anim_start(&anim);
}
void medve_game_drawer_reset(medve_game_drawer_t *d)
{
    if (!d || !d->panel) return;
    d->open=false;
    d->dragged=false;
    lv_anim_delete(d->panel,panel_y);
    lv_obj_set_y(d->panel,EDGE_Y);
    show_small_controls(d,true);
}
bool medve_game_drawer_busy(const medve_game_drawer_t *d)
{
    return d && d->panel && (d->open || lv_obj_get_y(d->panel)!=EDGE_Y);
}
static void open_legacy_gesture(lv_event_t *event)
{
    medve_game_drawer_t *d=lv_event_get_user_data(event);
    if(!d)return;
    const lv_event_code_t event_code=lv_event_get_code(event);
    lv_indev_t *indev=lv_indev_active();
    if(!indev)return;
    lv_point_t at;
    lv_indev_get_point(indev,&at);
    if(event_code==LV_EVENT_PRESSED){
        d->start_y=(int16_t)at.y;
        d->start_pos=(int16_t)lv_obj_get_y(d->panel);
        d->dragged=false;
    }else if(event_code==LV_EVENT_PRESSING){
        int dy=(int)at.y-d->start_y;
        if(dy>8 || dy<-8){
            d->dragged=true;
            lv_obj_remove_flag(d->scrim, LV_OBJ_FLAG_HIDDEN);
            int next=d->start_pos+dy;
            if(next>0)next=0;
            if(next<EDGE_Y)next=EDGE_Y;
            lv_obj_set_y(d->panel,next);
        }
    }else if(event_code==LV_EVENT_RELEASED){
        int dy=(int)at.y-d->start_y;
        /* Closed: tap or pull down opens. Open: pull up to close.
           The release threshold avoids accidental navigation on noise. */
        if (d->start_pos == 0)
            slide_to(d, d->dragged && dy < -75 ? EDGE_Y : 0);
        else
            slide_to(d, !d->dragged || dy > 75 ? 0 : EDGE_Y);
    }
}
static lv_obj_t *label(lv_obj_t *parent,const char *title,
                        int x,int y,int w,int h,uint32_t color)
{
    lv_obj_t *o=lv_label_create(parent);
    lv_obj_set_style_text_font(o,&medve_ru_font,0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_label_set_long_mode(o,LV_LABEL_LONG_WRAP);
    lv_obj_set_size(o,w,h);
    lv_obj_set_pos(o,x,y);
    lv_label_set_text(o,title);
    return o;
}
static lv_obj_t *button(lv_obj_t *parent,const char *title,
                         int x,int y,int w,int h,lv_event_cb_t action,
                         medve_game_drawer_t *d,bool enabled)
{
    lv_obj_t *b=lv_button_create(parent);
    lv_obj_set_pos(b,x,y);
    lv_obj_set_size(b,w,h);
    lv_obj_set_style_radius(b,6,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(COLOR_BUTTON),0);
    lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_t *caption=lv_label_create(b);
    lv_obj_set_style_text_font(caption,&medve_ru_font,0);
    lv_obj_set_style_text_color(caption,lv_color_hex(COLOR_TEXT),0);
    lv_label_set_text(caption,title);
    lv_obj_center(caption);
    if(!enabled)lv_obj_add_state(b,LV_STATE_DISABLED);
    else if(action)lv_obj_add_event_cb(b,action,LV_EVENT_CLICKED,d);
    return b;
}
static void resume_cb(lv_event_t *event)
{
    medve_game_drawer_t *d=lv_event_get_user_data(event);
    slide_to(d,EDGE_Y);
}
static void leave_to(medve_game_drawer_t *d,bool zoo)
{
    if(!d)return;
    /* Save only this pet; the other pet's namespace is never accessed. */
    if(d->leave)d->leave(d->leave_ctx);
    medve_game_drawer_reset(d);
    if(zoo)medve_zoo_ui_open();
    else medve_ui_home();
}
static void zoo_cb(lv_event_t *event)
{
    leave_to(lv_event_get_user_data(event),true);
}
static void home_cb(lv_event_t *event)
{
    leave_to(lv_event_get_user_data(event),false);
}
static void refresh_scene(medve_game_drawer_t *d)
{
    if(!d||!d->scene_name)return;
    const char *name=medve_scene_name(d->scene_at?d->scene_at(d->leave_ctx):medve_scene_current());
    lv_label_set_text_fmt(d->scene_name,"Сцена: %s",name?name:"?");
}
static void previous_scene(lv_event_t *event)
{
    medve_game_drawer_t *d=lv_event_get_user_data(event);
    if(d && d->scene_at)medve_scene_set(d->scene_at(d->leave_ctx));
    medve_scene_next(-1);
    if(d && d->scene_changed)d->scene_changed(d->leave_ctx);
    refresh_scene(d);
}
static void next_scene(lv_event_t *event)
{
    medve_game_drawer_t *d=lv_event_get_user_data(event);
    if(d && d->scene_at)medve_scene_set(d->scene_at(d->leave_ctx));
    medve_scene_next(1);
    if(d && d->scene_changed)d->scene_changed(d->leave_ctx);
    refresh_scene(d);
}
bool medve_game_drawer_create(medve_game_drawer_t *d,lv_obj_t *page,
                              void (*leave)(void *),void *context)
{
    if(!d||!page||d->panel)return false;
    memset(d,0,sizeof(*d));
    d->leave=leave;
    d->leave_ctx=context;
    d->scrim=lv_obj_create(page);
    lv_obj_set_pos(d->scrim,0,0);
    lv_obj_set_size(d->scrim,lv_pct(100),lv_pct(100));
    lv_obj_set_style_bg_color(d->scrim,lv_color_hex(0x000000),0);
    lv_obj_set_style_bg_opa(d->scrim,LV_OPA_50,0);
    lv_obj_set_style_border_width(d->scrim,0,0);
    lv_obj_remove_flag(d->scrim,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(d->scrim,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_HIDDEN);

    d->panel=lv_obj_create(page);
    lv_obj_set_size(d->panel,WIDTH,SHEET_HEIGHT);
    lv_obj_set_pos(d->panel,0,EDGE_Y);
    lv_obj_set_style_pad_all(d->panel,0,0);
    lv_obj_set_style_bg_color(d->panel,lv_color_hex(COLOR_TRAY),0);
    lv_obj_set_style_border_width(d->panel,0,0);
    lv_obj_set_style_radius(d->panel,0,0);
    lv_obj_remove_flag(d->panel,LV_OBJ_FLAG_SCROLLABLE);

    label(d->panel,"Настройки",10,8,138,26,COLOR_TEXT);
    lv_obj_t *resume=button(d->panel,"В игру",153,4,77,32,
                             resume_cb,d,true);
    lv_obj_set_style_bg_color(resume,lv_color_hex(COLOR_ACCENT),0);
    label(d->panel,"Питомец",13,47,190,24,COLOR_MUTED);
    button(d->panel,"Мои зверята",12,72,216,36,zoo_cb,d,true);
    label(d->panel,"Окружение",13,116,190,24,COLOR_MUTED);
    d->scene_name=label(d->panel,"Сцена: День",15,141,206,25,COLOR_TEXT);
    button(d->panel,"Раньше",12,170,102,32,previous_scene,d,true);
    button(d->panel,"Дальше",126,170,102,32,next_scene,d,true);
    button(d->panel,"Звук: позже",12,209,104,28,NULL,d,false);
    button(d->panel,"Wi-Fi: позже",124,209,104,28,NULL,d,false);
    lv_obj_t *home=button(d->panel,"Домой",50,241,140,29,home_cb,d,true);
    lv_obj_set_style_bg_color(home,lv_color_hex(COLOR_ACCENT),0);

    /* A shallow transparent pull-zone and a visible right-hand button.
       Neither obstructs the animal or its main status label. */
    d->edge=lv_obj_create(page);
    lv_obj_set_pos(d->edge,0,0);
    lv_obj_set_size(d->edge,200,9);
    lv_obj_set_style_bg_opa(d->edge,LV_OPA_TRANSP,0);
    lv_obj_set_style_border_width(d->edge,0,0);
    lv_obj_set_style_pad_all(d->edge,0,0);
    lv_obj_remove_flag(d->edge,LV_OBJ_FLAG_SCROLLABLE);
    d->tab=button(page,"...",202,0,36,26,NULL,d,true);
    /* Install drag handlers on two touch targets; no duplicate click. */
    const lv_event_code_t codes[]={
        LV_EVENT_PRESSED,LV_EVENT_PRESSING,LV_EVENT_RELEASED
    };
    for(unsigned i=0;i<sizeof(codes)/sizeof(codes[0]);i++){
        lv_obj_add_event_cb(d->edge,open_legacy_gesture,codes[i],d);
        lv_obj_add_event_cb(d->tab,open_legacy_gesture,codes[i],d);
        /* On an open sheet, drag upwards from the free header area. */
        lv_obj_add_event_cb(d->panel,open_legacy_gesture,codes[i],d);
    }
    refresh_scene(d);
    return true;
}
