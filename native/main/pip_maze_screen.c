/* Original Pip-KeyPet C maze.c with a real touch-button input adapter.
 * Keeps game state isolated from pet_t and NVS: caller applies one care
 * reward ONLY after an actual maze completion, never on launch/abort.
 * This module and Pip face canvas share one PSRAM buffer, but their LVGL
 * screens are mutually exclusive. LVGL and SPI always stay UI-owner-only.
 */
#include "pip_maze_screen.h"
#include "pip_maze_native.h"
#include "esp_timer.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "touch_layout.h"
enum { WIDTH=220,HEIGHT=176,SIDE=168,LEFT=26,TOP=4,
       CELLS=5,WALL_LIMIT=CELLS*CELLS*4 };
typedef struct {float dx,dy;} touch_dir_t;
static const touch_dir_t controls[4]={
    {-1.0f,0.0f},{1.0f,0.0f},{0.0f,-1.0f},{0.0f,1.0f}
};
static medve_pip_maze_t game;
static lv_obj_t *maze_page,*maze_canvas,*maze_status,*back_page;
static uint16_t *surface;
static medve_pip_maze_reward_t (*on_victory)(void);
static float direction_x,direction_y;
static uint32_t current_seed;
static int64_t last_us;
static bool ready;

/* Surface pixels are native RGB565, the same format as Pip's face.c. */
static void rect(int x0,int y0,int x1,int y1,uint16_t rgb565)
{
    if(!surface||x1<=0||y1<=0||x0>=WIDTH||y0>=HEIGHT)return;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>WIDTH)x1=WIDTH;
    if(y1>HEIGHT)y1=HEIGHT;
    if(x1<=x0||y1<=y0)return;
    for(int y=y0;y<y1;++y){
        uint16_t *row=surface+(size_t)y*WIDTH;
        for(int x=x0;x<x1;++x)row[x]=rgb565;
    }
}
static void draw(void)
{
    if(!ready||!game.started)return;
    for(int y=0;y<HEIGHT;++y){
        uint16_t *row=surface+(size_t)y*WIDTH;
        for(int x=0;x<WIDTH;++x)row[x]=UINT16_C(0x1082);
    }
    rect(LEFT,TOP,LEFT+SIDE,TOP+SIDE,UINT16_C(0xFFFF));
    /* Bright goal is drawn behind the maze walls and the ball. */
    const int goal=SIDE-SIDE/CELLS;
    rect(LEFT+goal+9,TOP+goal+9,
         LEFT+SIDE-9,TOP+SIDE-9,UINT16_C(0x07E0));
    float walls[WALL_LIMIT][4];
    const int count=maze_rects(&game.maze,walls,WALL_LIMIT);
    for(int i=0;i<count;++i)
        rect(LEFT+(int)floorf(walls[i][0]),
             TOP+(int)floorf(walls[i][1]),
             LEFT+(int)ceilf(walls[i][2]),
             TOP+(int)ceilf(walls[i][3]),UINT16_C(0x001F));
    const int cx=LEFT+(int)lroundf(game.maze.x);
    const int cy=TOP+(int)lroundf(game.maze.y);
    const int radius=(int)game.maze.r-2;
    for(int y=-radius;y<=radius;++y)
        for(int x=-radius;x<=radius;++x)
            if(x*x+y*y<=radius*radius)
                rect(cx+x,cy+y,cx+x+1,cy+y+1,UINT16_C(0xF800));
    lv_obj_invalidate(maze_canvas);
}
static void timer_cb(lv_timer_t *t)
{
    (void)t;
    if(!ready||lv_screen_active()!=maze_page||
       !game.started||game.completed)return;
    const int64_t now=esp_timer_get_time();
    int64_t elapsed=now-last_us;
    last_us=now;
    if(elapsed<=0)return;
    /* Never fast-forward physical motion after an LVGL stall. */
    if(elapsed>50000)elapsed=50000;
    const float old_x=game.maze.x,old_y=game.maze.y;
    const bool victory=medve_pip_maze_tick(&game,direction_x,
                                            direction_y,elapsed/1000000.0f);
    if(victory){
        direction_x=direction_y=0;
        const medve_pip_maze_reward_t reward=on_victory
            ? on_victory() : MEDVE_PIP_MAZE_REWARD_NONE;
        const char *status="Готово!";
        switch(reward){
        case MEDVE_PIP_MAZE_REWARD_ACCEPTED: status="Готово! Пип доволен."; break;
        case MEDVE_PIP_MAZE_REWARD_ASLEEP: status="Готово! Пип спит."; break;
        case MEDVE_PIP_MAZE_REWARD_TIRED: status="Готово! Пип устал."; break;
        case MEDVE_PIP_MAZE_REWARD_NONE: break;
        }
        lv_label_set_text(maze_status,status);
    }
    if(victory||fabsf(game.maze.x-old_x)>0.25f||
       fabsf(game.maze.y-old_y)>0.25f)draw();
}
static void input_cb(lv_event_t *event)
{
    if(!game.started||game.completed)return;
    const lv_event_code_t code=lv_event_get_code(event);
    if(code==LV_EVENT_PRESSED){
        const touch_dir_t *direction=lv_event_get_user_data(event);
        if(direction){
            direction_x=direction->dx;
            direction_y=direction->dy;
        }
    }else if(code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST){
        direction_x=direction_y=0;
    }
}
static void restart_cb(lv_event_t *event)
{
    (void)event;
    current_seed+=UINT32_C(0x9e3779b9);
    (void)medve_pip_maze_screen_open(current_seed);
}
static void back_cb(lv_event_t *event)
{
    (void)event;
    medve_pip_maze_cancel(&game);
    direction_x=direction_y=0;
    if(back_page)lv_screen_load(back_page);
}
static lv_obj_t *button(lv_obj_t *page,const char *label,int x,int y,
                         int w,int h,lv_event_cb_t action,void *arg)
{
    lv_obj_t *obj=lv_button_create(page);
    lv_obj_set_pos(obj,x,y);
    lv_obj_set_size(obj,w,h);
    lv_obj_set_style_bg_color(obj,lv_color_hex(0x0F766E),0);
    lv_obj_t *text=lv_label_create(obj);
    lv_obj_set_style_text_font(text,MEDVE_TOUCH_FONT,0);
    lv_label_set_text(text,label);
    medve_touch_caption(obj,text,w);
    lv_obj_center(text);
    if(action==input_cb){
        lv_obj_add_event_cb(obj,action,LV_EVENT_PRESSED,arg);
        lv_obj_add_event_cb(obj,action,LV_EVENT_RELEASED,arg);
        lv_obj_add_event_cb(obj,action,LV_EVENT_PRESS_LOST,arg);
    }else{
        /* Navigation fires only on complete clicks, not on press. */
        lv_obj_add_event_cb(obj,action,LV_EVENT_CLICKED,arg);
    }
    return obj;
}
bool medve_pip_maze_screen_create(uint16_t *shared_canvas,
                                  lv_obj_t *return_screen,
                                  medve_pip_maze_reward_t (*won_once)(void))
{
    if(ready||!shared_canvas||!return_screen)return false;
    surface=shared_canvas;
    back_page=return_screen;
    on_victory=won_once;
    maze_page=lv_obj_create(NULL);
    if(!maze_page)return false;
    lv_obj_set_style_pad_all(maze_page,0,0);
    lv_obj_remove_flag(maze_page,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *heading=lv_label_create(maze_page);
    lv_obj_set_style_text_font(heading,MEDVE_TOUCH_FONT,0);
    lv_label_set_text(heading,"Пип: Лабиринт");
    lv_obj_align(heading,LV_ALIGN_TOP_MID,0,5);
    maze_canvas=lv_canvas_create(maze_page);
    lv_canvas_set_buffer(maze_canvas,surface,WIDTH,HEIGHT,
                         LV_COLOR_FORMAT_RGB565);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_align(maze_canvas,LV_ALIGN_TOP_MID,0,50);
#else
    lv_obj_set_pos(maze_canvas,10,37);
#endif
    maze_status=lv_label_create(maze_page);
    lv_obj_set_style_text_font(maze_status,MEDVE_TOUCH_FONT,0);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_width(maze_status,344);
    lv_obj_set_style_text_align(maze_status,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(maze_status,LV_ALIGN_TOP_MID,0,244);
#else
    lv_obj_set_pos(maze_status,5,220);
#endif
    lv_label_set_text(maze_status,"Веди шар к зелёному углу");
    const char *arrows[4]={"<",">","^","v"};
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    for(int i=0;i<4;i++)
        (void)button(maze_page,arrows[i],12+i*87,309,83,66,
                     input_cb,(void *)&controls[i]);
    (void)button(maze_page,"Назад",12,383,166,60,back_cb,NULL);
    (void)button(maze_page,"Заново",190,383,166,60,restart_cb,NULL);
#else
    for(int i=0;i<4;i++)
        (void)button(maze_page,arrows[i],6+i*58,252,52,32,
                     input_cb,(void *)&controls[i]);
    (void)button(maze_page,"Назад",5,290,110,28,back_cb,NULL);
    (void)button(maze_page,"Заново",125,290,110,28,restart_cb,NULL);
#endif
    lv_timer_create(timer_cb,40,NULL);
    ready=true;
    return true;
}
bool medve_pip_maze_screen_open(uint32_t seed)
{
    if(!ready||!surface||!back_page)return false;
    if(!medve_pip_maze_begin(&game,CELLS,SIDE,seed))return false;
    current_seed=seed;
    last_us=esp_timer_get_time();
    direction_x=direction_y=0;
    lv_label_set_text(maze_status,"Веди шар к зелёному углу");
    draw();
    lv_screen_load(maze_page);
    return true;
}
