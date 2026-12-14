#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct lv_obj_t lv_obj_t;
typedef struct event_sink event_sink_t;
typedef struct { unsigned unused; } lv_font_t;
typedef struct {
    struct { unsigned magic, cf, w, h, stride; } header;
    size_t data_size;
    const uint8_t *data;
} lv_image_dsc_t;
enum { LV_IMAGE_HEADER_MAGIC=0x19, LV_OBJ_FLAG_SCROLL_ON_FOCUS=128 };
typedef struct { unsigned unused; } lv_timer_t;
typedef int lv_event_code_t;
typedef struct { void *user_data; lv_event_code_t code; } lv_event_t;
typedef struct { int x,y; } lv_point_t;
typedef struct { int x1,y1,x2,y2; } lv_area_t;
typedef struct { lv_point_t point; } lv_indev_t;
typedef void (*lv_event_cb_t)(lv_event_t *);
typedef void (*lv_timer_cb_t)(lv_timer_t *);
struct event_sink { lv_event_cb_t call; void *ctx; };
struct lv_obj_t {
    char text[384];
    int x,y,w,h;
    bool canvas, disabled, hidden, press_lock;
    const lv_image_dsc_t *image_src;
    lv_obj_t *parent;
    event_sink_t events[5];
};
enum { LV_EVENT_CLICKED=1, LV_OBJ_FLAG_SCROLLABLE=2, LV_OBJ_FLAG_CLICKABLE=4,
       LV_EVENT_PRESSED=20, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST,
       LV_OBJ_FLAG_HIDDEN=16, LV_OBJ_FLAG_PRESS_LOCK=32, LV_STATE_DISABLED=8, LV_TEXT_ALIGN_CENTER=1, LV_COLOR_FORMAT_RGB565=1 };
lv_obj_t *lv_obj_get_child(const lv_obj_t *,int);
lv_obj_t *lv_obj_create(lv_obj_t *);
lv_obj_t *lv_label_create(lv_obj_t *);
lv_obj_t *lv_button_create(lv_obj_t *);
lv_obj_t *lv_canvas_create(lv_obj_t *);
lv_obj_t *lv_image_create(lv_obj_t *);
void lv_image_set_src(lv_obj_t *,const void *);
void lv_obj_set_style_text_font(lv_obj_t *,const lv_font_t *,int);
void lv_obj_set_style_text_align(lv_obj_t *,int,int);
void lv_obj_set_style_bg_color(lv_obj_t *,uint32_t,int);
void lv_obj_set_style_text_color(lv_obj_t *,uint32_t,int);
void lv_obj_set_style_pad_all(lv_obj_t *,int,int);
void lv_obj_set_style_border_width(lv_obj_t *,int,int);
void lv_obj_set_size(lv_obj_t *,int,int);
void lv_obj_set_width(lv_obj_t *,int);
void lv_obj_set_pos(lv_obj_t *,int,int);
void lv_obj_remove_flag(lv_obj_t *,int);
void lv_obj_add_flag(lv_obj_t *,int);
bool lv_obj_has_flag(const lv_obj_t *,int);
void lv_obj_center(lv_obj_t *);
void lv_obj_add_event_cb(lv_obj_t *,lv_event_cb_t,int,void *);
void lv_obj_get_coords(const lv_obj_t *,lv_area_t *);
void lv_obj_invalidate(lv_obj_t *);
void lv_canvas_set_buffer(lv_obj_t *,void *,int,int,int);
void lv_label_set_text(lv_obj_t *,const char *);
const char *lv_label_get_text(const lv_obj_t *);
lv_obj_t *lv_screen_active(void);
void lv_screen_load(lv_obj_t *);
lv_timer_t *lv_timer_create(lv_timer_cb_t,uint32_t,void *);
lv_indev_t *lv_indev_active(void);
void lv_indev_get_point(const lv_indev_t *,lv_point_t *);
void *lv_event_get_user_data(lv_event_t *);
uint32_t lv_color_hex(uint32_t);

void lv_obj_add_state(lv_obj_t *,int);
void lv_obj_remove_state(lv_obj_t *,int);
enum { LV_LABEL_LONG_WRAP=1, LV_ALIGN_TOP_MID, LV_ALIGN_BOTTOM_LEFT,
       LV_ALIGN_BOTTOM_RIGHT, LV_ALIGN_BOTTOM_MID, LV_ALIGN_CENTER, LV_ALIGN_LEFT_MID,
       LV_DIR_VER, LV_SCROLLBAR_MODE_ACTIVE, LV_FLEX_FLOW_COLUMN };
void lv_label_set_long_mode(lv_obj_t *,int);
void lv_obj_set_style_radius(lv_obj_t *,int,int);
void lv_obj_align(lv_obj_t *,int,int,int);
void lv_obj_set_style_pad_row(lv_obj_t *,int,int);
void lv_obj_set_scroll_dir(lv_obj_t *,int);
void lv_obj_set_scrollbar_mode(lv_obj_t *,int);
void lv_obj_set_flex_flow(lv_obj_t *,int);
lv_event_code_t lv_event_get_code(lv_event_t *);
