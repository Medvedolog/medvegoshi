#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "board_battery.h"
#include "board_sd_diag.h"
typedef struct event { const void *arg; } lv_event_t;
typedef void (*lv_event_cb_t)(lv_event_t *);
typedef struct node {
    char text[256];
    unsigned flags;
    int x,y,w,h;
    struct node *parent;
    lv_event_cb_t cb;
    void *arg;
} lv_obj_t;
enum { ESP_OK=0, LV_OBJ_FLAG_HIDDEN=1, LV_OBJ_FLAG_CLICKABLE=2,
       LV_OBJ_FLAG_SCROLLABLE=4, LV_ALIGN_TOP_MID=5, LV_EVENT_CLICKED=6,
       MALLOC_CAP_INTERNAL=1, MALLOC_CAP_8BIT=2, MALLOC_CAP_SPIRAM=4 };
#ifndef BOARD_LCD_WIDTH
#define BOARD_LCD_WIDTH 240
#endif
#ifndef BOARD_LCD_HEIGHT
#define BOARD_LCD_HEIGHT 320
#endif
typedef enum {
    MEDVE_DIAG_AUDIO_OFF, MEDVE_DIAG_AUDIO_READY, MEDVE_DIAG_AUDIO_BUSY,
    MEDVE_DIAG_AUDIO_SENT, MEDVE_DIAG_AUDIO_ERROR
} medve_diag_audio_t;
static lv_obj_t pool[34], *visible, *screen_diag;
static bool diag_touch_mode,diag_touch_down,diag_touch_mirror;
static int32_t diag_touch_x,diag_touch_y;
static unsigned size,touch_reads_failed;
static uint8_t lcd_rgb=0x48;
static bool lcd_fail;
static medve_diag_audio_t audio=MEDVE_DIAG_AUDIO_OFF;
static medve_sd_diag_state_t sd=MEDVE_SD_IDLE;
static unsigned audio_requests,sd_requests;
static void *lv_event_get_user_data(lv_event_t *e) { return (void *)e->arg; }
static lv_obj_t *lv_obj_create(lv_obj_t *p)
{ assert(size<sizeof pool/sizeof *pool);pool[size].parent=p;return &pool[size++]; }
static lv_obj_t *lv_button_create(lv_obj_t *p) {return lv_obj_create(p);}
static lv_obj_t *make_page(void) { return lv_obj_create(NULL); }
static void lv_label_set_text(lv_obj_t *o,const char *s)
{ assert(strlen(s)<sizeof o->text);strcpy(o->text,s); }
static const char *lv_label_get_text(lv_obj_t *o){return o->text;}
static lv_obj_t *make_label(lv_obj_t *p,const char *s,int w)
{ lv_obj_t *o=lv_obj_create(p);lv_label_set_text(o,s);o->w=w;return o; }
static void lv_obj_add_flag(lv_obj_t *o,unsigned f){o->flags|=f;}
static void lv_obj_remove_flag(lv_obj_t *o,unsigned f){o->flags&=~f;}
static void lv_obj_set_pos(lv_obj_t *o,int x,int y){o->x=x;o->y=y;}
static void lv_obj_set_size(lv_obj_t *o,int w,int h){o->w=w;o->h=h;}
static void lv_obj_align(lv_obj_t *o,int a,int x,int y)
{ assert(a==LV_ALIGN_TOP_MID);lv_obj_set_pos(o,x,y); }
static void lv_obj_set_style_radius(lv_obj_t *o,int v,int sel) {(void)o;(void)v;(void)sel;}
#define lv_obj_set_style_pad_all lv_obj_set_style_radius
#define lv_obj_set_style_border_width lv_obj_set_style_radius
static void lv_obj_set_style_bg_color(lv_obj_t *o,uint32_t v,int sel) {(void)o;(void)v;(void)sel;}
static uint32_t lv_color_hex(uint32_t rgb){return rgb;}
static void lv_obj_center(lv_obj_t *o){(void)o;}
static void lv_obj_invalidate(lv_obj_t *o){assert(o==visible);}
static void lv_obj_add_event_cb(lv_obj_t *o,lv_event_cb_t callback,int code,void *arg)
{ assert(code==LV_EVENT_CLICKED);o->cb=callback;o->arg=arg; }
static void lv_screen_load(lv_obj_t *o){visible=o;}
static lv_obj_t *lv_screen_active(void){return visible;}
static void back_cb(lv_event_t *e){(void)e;visible=NULL;}
static int send_cmd(uint8_t cmd){assert(cmd==0x36);return lcd_fail?-1:ESP_OK;}
static int send_param4(const uint8_t *b,unsigned n)
{ assert(n==1);lcd_rgb=*b;return ESP_OK; }
static unsigned heap_caps_get_free_size(unsigned caps)
{ return caps==MALLOC_CAP_SPIRAM?804*1024:105*1024; }
bool medve_board_battery_init(void){return true;}
bool medve_board_battery_read(medve_board_battery_t *out)
{ *out=(medve_board_battery_t){.millivolts=3814,.calibrated=true};return true;}
static bool medve_audio_diag_start(void)
{
    ++audio_requests;
    if(audio==MEDVE_DIAG_AUDIO_READY){audio=MEDVE_DIAG_AUDIO_BUSY;return true;}
    return false;
}
static medve_diag_audio_t medve_audio_diag_state(void){return audio;}
bool medve_sd_diag_start(void){++sd_requests;sd=MEDVE_SD_BUSY;return true;}
medve_sd_diag_state_t medve_sd_diag_state(void){return sd;}
#include "board_diag_ui.inc"

static void pick(unsigned i)
{
    lv_event_t e={.arg=&diag_rows[i].kind};
    diag_select(&e);
    assert(visible==diag_detail && diag_kind==(int)i);
}
int main(void)
{
    screen_diag=make_page();
    diag_pages();
    assert(diag_colors->w==BOARD_LCD_WIDTH);
    int end=0;
    for (unsigned i=0;i<size;++i) {
        if(pool[i].parent!=diag_colors)continue;
        assert(pool[i].x==end && pool[i].w>0);
        end+=pool[i].w;
    }
    assert(end==BOARD_LCD_WIDTH);
    visible=screen_diag;
    assert(!audio_requests && !sd_requests);
    pick(DIAG_SCREEN);
    diag_flip(NULL);assert(lcd_rgb==0x08);
    lcd_fail=true;diag_leave(NULL);assert(visible==diag_detail && lcd_rgb==0x08);
    lcd_fail=false;diag_leave(NULL);assert(visible==screen_diag && lcd_rgb==0x48);
    pick(DIAG_TOUCH);
    diag_touch_down=true;diag_touch_x=0;diag_touch_y=0;diag_poll();
    assert(strstr(diag_info->text,"X=0  Y=0") && !diag_cross[0]->flags);
    diag_flip(NULL);assert(diag_touch_mirror);
    diag_leave(NULL);assert(!diag_touch_mode && !diag_touch_mirror);
    pick(DIAG_MEMORY);assert(strstr(diag_info->text,"105") && strstr(diag_info->text,"804"));
    diag_leave(NULL);
    pick(DIAG_POWER);assert(strstr(diag_info->text,"3,814"));diag_leave(NULL);
    pick(DIAG_SOUND);assert(strstr(diag_info->text,"недоступен"));diag_leave(NULL);
    audio=MEDVE_DIAG_AUDIO_READY;pick(DIAG_SOUND);assert(audio==MEDVE_DIAG_AUDIO_BUSY);
    audio=MEDVE_DIAG_AUDIO_SENT;diag_poll();assert(strstr(diag_info->text,"на слух"));
    diag_leave(NULL);
    pick(DIAG_MIC);assert(strstr(diag_info->text,"Захват не включён"));diag_leave(NULL);
    pick(DIAG_SD);assert(sd_requests==1 && sd==MEDVE_SD_BUSY);
    sd=MEDVE_SD_READ_OK;diag_poll();assert(strstr(diag_info->text,"512"));
    diag_leave(NULL);
    assert(visible==screen_diag && !diag_touch_mode && audio_requests==2 && sd_requests==1);
    puts("Diagnostics UI: all seven tests, live results, no boot actions, mirror restoration");
    return 0;
}
