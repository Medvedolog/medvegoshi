/* Native 14-pet catalogue: dedicated Pip/Ryska and shared adult Zoo.
 * Named rows never replace saves; Surprise reserves only an unused slot.
 */
#include "zoo_ui.h"
#include "zoo_companion_service.h"
#include "zoo_catalog.h"
#include "zoo_art.h"
#include "zoo_game_screen.h"
#include "zoo_wall_clock.h"
#include "pip_screen.h"
#include "ryska_screen.h"
#include <stdio.h>
#include <string.h>
#include "lvgl.h"

#include "touch_layout.h"
extern void medve_ui_home(void);

static lv_obj_t *zoo_list_page;
static lv_obj_t *zoo_heading;
static lv_obj_t *animal_caption[MEDVE_ZOO_PET_COUNT];
static lv_image_dsc_t animal_portraits[MEDVE_ZOO_PET_COUNT];
static bool caption_fault[MEDVE_ZOO_PET_COUNT];
static lv_obj_t *zoo_detail_page;
static lv_obj_t *detail_name;
static lv_obj_t *detail_status;
static bool pip_ready;
static bool ryska_ready;

static lv_obj_t *make_page(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x111827), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xF8FAFC), 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 6, 0);
    return screen;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int width)
{
    lv_obj_t *o = lv_label_create(parent);
    lv_obj_set_style_text_font(o, &medve_ru_font, 0);
    lv_obj_set_width(o, width);
    lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(o, LV_LABEL_LONG_WRAP);
    lv_label_set_text(o, text);
    return o;
}

static void back_home(lv_event_t *event)
{
    (void)event;
    medve_ui_home();
}

static void update_brain_warnings(lv_timer_t *timer);

static void back_to_list(lv_event_t *event)
{
    (void)event;
    if (zoo_list_page) { lv_screen_load(zoo_list_page); update_brain_warnings(NULL); }
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text,
                              int width, int height, lv_event_cb_t callback,
                              void *user_data)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_radius(button, 7, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x0F766E), 0);
    lv_obj_t *caption = make_label(button, text, width - 18);
    lv_obj_center(caption);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user_data);
    return button;
}

enum { CLOCK_FIELDS=6 };
typedef struct { unsigned field; int direction; } clock_adjustment_t;
static lv_obj_t *clock_page, *clock_status, *clock_fields[CLOCK_FIELDS];
static medve_zoo_calendar_t clock_draft;
static clock_adjustment_t clock_adjustments[CLOCK_FIELDS][2];
static void show_clock_fields(void)
{
    const int o=clock_draft.utc_offset_min;
    const unsigned mag=(unsigned)(o<0?-o:o);
    char text[24];
    const int fields[]={clock_draft.year,clock_draft.month,clock_draft.day,
                        clock_draft.hour,clock_draft.minute};
    for (unsigned i=0;i<5;++i) {
        snprintf(text,sizeof text,"%02d",fields[i]);
        lv_label_set_text(clock_fields[i],text);
    }
    snprintf(text,sizeof text,"UTC%c%02u:%02u",o<0?'-':'+',mag/60,mag%60);
    lv_label_set_text(clock_fields[5],text);
}
static int step_wrap(int value,int step,int min,int max)
{
    value+=step;
    return value<min ? max : value>max ? min : value;
}
static void adjust_clock(lv_event_t *event)
{
    const clock_adjustment_t *a=lv_event_get_user_data(event);
    if (!a) return;
    const int step=a->direction;
    switch(a->field) {
        case 0: clock_draft.year=step_wrap(clock_draft.year,step,2024,2099); break;
        case 1: clock_draft.month=step_wrap(clock_draft.month,step,1,12); break;
        case 2: clock_draft.day=step_wrap(clock_draft.day,step,1,
            (int)medve_zoo_calendar_month_days(clock_draft.year,clock_draft.month)); break;
        case 3: clock_draft.hour=step_wrap(clock_draft.hour,step,0,23); break;
        case 4: clock_draft.minute=step_wrap(clock_draft.minute,step,0,59); break;
        case 5: clock_draft.utc_offset_min=step_wrap(clock_draft.utc_offset_min,step*15,-720,840); break;
        default: return;
    }
    const int last=(int)medve_zoo_calendar_month_days(clock_draft.year,clock_draft.month);
    if (clock_draft.day>last) clock_draft.day=last;
    lv_label_set_text(clock_status,"Время питомцев");
    show_clock_fields();
}
static void apply_clock(lv_event_t *event)
{
    (void)event;
    if (medve_zoo_wall_clock_set(&clock_draft)) lv_screen_load(zoo_list_page);
    else lv_label_set_text(clock_status,"Часы не установлены");
}
static void open_clock(lv_event_t *event)
{
    (void)event;
    if (!clock_page) {
        static const char *names[]={"Год","Месяц","День","Часы","Минуты","Пояс"};
        clock_page=make_page();
        clock_status=make_label(clock_page,"Время питомцев",220);
        lv_obj_align(clock_status,LV_ALIGN_TOP_MID,0,6);
        for (unsigned i=0;i<CLOCK_FIELDS;++i) {
            const int y=32+(int)i*36;
            lv_obj_t *name=make_label(clock_page,names[i],64);
            lv_obj_set_pos(name,1,y+7);
            clock_fields[i]=make_label(clock_page,"",82);
            lv_obj_set_pos(clock_fields[i],67,y+7);
            for (unsigned j=0;j<2;++j) {
                clock_adjustments[i][j]=(clock_adjustment_t){i,j?1:-1};
                lv_obj_t *b=make_button(clock_page,j?"+":"-",35,33,adjust_clock,&clock_adjustments[i][j]);
                lv_obj_set_pos(b,151+(int)j*38,y);
            }
        }
        lv_obj_t *cancel=make_button(clock_page,"Отмена",102,39,back_to_list,NULL);
        lv_obj_align(cancel,LV_ALIGN_BOTTOM_LEFT,0,-12);
        lv_obj_t *apply=make_button(clock_page,"Установить",112,39,apply_clock,NULL);
        lv_obj_align(apply,LV_ALIGN_BOTTOM_RIGHT,0,-12);
    }
    if (!medve_zoo_wall_clock_get(&clock_draft))
        clock_draft=(medve_zoo_calendar_t){.year=2026,.month=1,.day=1,.hour=12};
    lv_label_set_text(clock_status,"Время питомцев");
    show_clock_fields();
    lv_screen_load(clock_page);
}

static void choose_animal(lv_event_t *event)
{
    const medve_zoo_pet_t *animal =
        (const medve_zoo_pet_t *)lv_event_get_user_data(event);
    if (!animal) return;
    if (animal->playable && strcmp(animal->id, "pip") == 0 && pip_ready) {
        medve_pip_screen_open_with_back(zoo_list_page);
        return;
    }
    if (animal->playable && strcmp(animal->id, "ryska") == 0 && ryska_ready) {
        medve_ryska_screen_open_with_back(zoo_list_page);
        return;
    }
    const medve_zoo_open_result_t result=animal->playable ? MEDVE_ZOO_OPEN_UNAVAILABLE :
        medve_zoo_game_open(animal,zoo_list_page);
    if (result==MEDVE_ZOO_OPEN_OK) return;
    lv_label_set_text(detail_name, result==MEDVE_ZOO_OPEN_SURPRISE_PENDING ? "Сюрприз" : animal->name_ru);
    lv_label_set_text(detail_status, result==MEDVE_ZOO_OPEN_SURPRISE_PENDING ?
        "Сначала вылупи яйцо-сюрприз." : result==MEDVE_ZOO_OPEN_NEEDS_CLOCK ?
        "Выставь дату и время.\nВ списке зверят: Часы.\nСохранение не изменилось." :
        "Экран временно недоступен.\nСохранения не меняются.");
    lv_screen_load(zoo_detail_page);
}

static void choose_surprise(lv_event_t *event)
{
    (void)event;
    const medve_zoo_open_result_t result=medve_zoo_game_surprise_open(zoo_list_page);
    if (result==MEDVE_ZOO_OPEN_OK) return;
    lv_label_set_text(detail_name,"Сюрприз");
    lv_label_set_text(detail_status,result==MEDVE_ZOO_OPEN_NO_EMPTY_SLOTS ?
        "Нет свободных слотов.\nСохранения не изменились." :
        "Яйцо недоступно.\nПроверь хранилище.");
    lv_screen_load(zoo_detail_page);
}
static lv_obj_t *make_animal_row(lv_obj_t *list, const medve_zoo_pet_t *animal, size_t i)
{
    lv_obj_t *item=lv_button_create(list);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_size(item,322,72);
    medve_touch_feedback(item);
#else
    lv_obj_set_size(item,204,39);
#endif
    lv_obj_set_style_radius(item,7,0);
    lv_obj_set_style_bg_color(item,lv_color_hex(0x0F766E),0);
    lv_obj_set_style_pad_all(item,0,0);
    /* Keep a single touch target: dragging from either child scrolls the list. */
    lv_obj_remove_flag(item,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    const uint16_t *pixels=medve_zoo_art_portrait(animal->id);
    if (pixels) {
        lv_image_dsc_t *d=&animal_portraits[i];
        *d=(lv_image_dsc_t){
            .header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,
                     .w=MEDVE_ZOO_PORTRAIT_SIDE,.h=MEDVE_ZOO_PORTRAIT_SIDE,
                     .stride=2*MEDVE_ZOO_PORTRAIT_SIDE},
            .data_size=2*MEDVE_ZOO_PORTRAIT_SIDE*MEDVE_ZOO_PORTRAIT_SIDE,
            .data=(const uint8_t *)pixels,
        };
        lv_obj_t *portrait=lv_image_create(item);
        lv_obj_remove_flag(portrait,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_image_set_src(portrait,d);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        lv_obj_align(portrait, LV_ALIGN_LEFT_MID, 15, 0);
#else
        lv_obj_set_pos(portrait,8,5);
#endif
    }
    lv_obj_t *caption=make_label(item,animal->name_ru,pixels?152:188);
    animal_caption[i]=caption;
    lv_obj_remove_flag(caption,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_style_text_font(caption,MEDVE_TOUCH_FONT,0);
    lv_obj_set_width(caption,pixels?260:300);
    if (pixels) lv_obj_align(caption,LV_ALIGN_LEFT_MID,48,0);
    else lv_obj_center(caption);
#else
    if (pixels) lv_obj_align(caption,LV_ALIGN_LEFT_MID,44,0);
    else lv_obj_center(caption);
#endif
    lv_obj_add_event_cb(item,choose_animal,LV_EVENT_CLICKED,(void *)animal);
    return item;
}

static void update_brain_warnings(lv_timer_t *timer)
{
    (void)timer;
    if(lv_screen_active()!=zoo_list_page)return;
    bool any_fault=false;
    for(size_t i=0;i<medve_zoo_count();++i) {
        const medve_zoo_pet_t *p=medve_zoo_at(i);
        const bool fault=!p->playable && medve_zoo_companion_save_fault(p->id);
        any_fault|=fault;
        if(fault==caption_fault[i])continue;
        caption_fault[i]=fault;
        char line[64];
        snprintf(line,sizeof line,"%s%s",p->name_ru,fault?" *":"");
        lv_label_set_text(animal_caption[i],line);
    }
    const char *title=any_fault?"Зверята: * сбой обучения":"Мои зверята (14)";
    if(strcmp(lv_label_get_text(zoo_heading),title))lv_label_set_text(zoo_heading,title);
}

bool medve_zoo_ui_create(bool pip_available, bool ryska_available)
{
    if (zoo_list_page) return false;
    pip_ready = pip_available;
    ryska_ready = ryska_available;

    zoo_list_page = make_page();
    zoo_heading = make_label(zoo_list_page, "Мои зверята (14)", 220);
    lv_obj_align(zoo_heading, LV_ALIGN_TOP_MID, 0, 5);

    lv_obj_t *list = lv_obj_create(zoo_list_page);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_style_text_font(zoo_heading,MEDVE_TOUCH_FONT,0);
    lv_obj_set_width(zoo_heading,340);
    lv_obj_set_size(list, 342, 324);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 41);
#else
    lv_obj_set_size(list, 224, 230);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 37);
#endif
    lv_obj_set_style_bg_color(list, lv_color_hex(0x1F2937), 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 5, 0);
    lv_obj_set_style_pad_row(list, 5, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_t *surprise=make_button(list,"Сюрприз",322,72,choose_surprise,NULL);
    lv_obj_remove_flag(surprise, LV_OBJ_FLAG_PRESS_LOCK);
    medve_touch_caption(surprise,lv_obj_get_child(surprise,0),322);
#else
    (void)make_button(list,"Сюрприз",204,39,choose_surprise,NULL);
#endif

    for (size_t i = 0; i < medve_zoo_count(); ++i) {
        const medve_zoo_pet_t *animal = medve_zoo_at(i);
        lv_obj_t *item=make_animal_row(list,animal,i);
        const bool available = !animal->playable ||
            ((strcmp(animal->id, "pip") == 0 && pip_ready) ||
             (strcmp(animal->id, "ryska") == 0 && ryska_ready));
        if (!available)
            lv_obj_set_style_bg_color(item, lv_color_hex(0x374151), 0);
    }
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_t *home=make_button(zoo_list_page,"В меню",157,64,back_home,NULL);
    lv_obj_t *clock=make_button(zoo_list_page,"Часы",157,64,open_clock,NULL);
    medve_touch_caption(home,lv_obj_get_child(home,0),157);
    medve_touch_caption(clock,lv_obj_get_child(clock,0),157);
    lv_obj_align(home,LV_ALIGN_BOTTOM_MID,-84,-4);
    lv_obj_align(clock,LV_ALIGN_BOTTOM_MID,84,-4);
#else
    lv_obj_t *home=make_button(zoo_list_page,"В меню",102,39,back_home,NULL);
    lv_obj_align(home,LV_ALIGN_BOTTOM_MID,-55,-4);
    lv_obj_t *clock=make_button(zoo_list_page,"Часы",102,39,open_clock,NULL);
    lv_obj_align(clock,LV_ALIGN_BOTTOM_MID,55,-4);
#endif

    zoo_detail_page = make_page();
    detail_name = make_label(zoo_detail_page, "", 220);
    lv_obj_align(detail_name, LV_ALIGN_TOP_MID, 0, 20);
    detail_status = make_label(zoo_detail_page, "", 215);
    lv_obj_align(detail_status, LV_ALIGN_CENTER, 0, -13);
    lv_obj_t *back = make_button(zoo_detail_page, "К зверятам", 202, 42,
                                 back_to_list, NULL);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -10);
    (void)lv_timer_create(update_brain_warnings,300,NULL);
    return true;
}

void medve_zoo_ui_open(void)
{
    if (zoo_list_page) { lv_screen_load(zoo_list_page); update_brain_warnings(NULL); }
}
