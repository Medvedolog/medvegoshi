/* Ryska: original procedural character geometry rendered by native C.
 * 12 poses compiled from zoo/animals/ryska/face.py; a separate pet_t
 * saved only into the isolated medve_ryska NVS namespace on fresh installs.
 * This is an interactive game preview, NOT the complete Zoo port.
 */
#include "ryska_screen.h"
#include "ryska_art.h"
#include "ryska_nvs.h"
#include "pip_care_native.h"
#include "game_scene.h"
#include "game_drawer.h"
#include "game_hud.h"
#include "snn_lab.h"
#include "pet.h"
#include "lvgl.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "touch_layout.h"
extern void medve_zoo_ui_open(void);

enum { RYSKA_W = 220, RYSKA_H = 176 };
static lv_obj_t *screen;
static lv_obj_t *return_screen;
static lv_obj_t *canvas;
static lv_obj_t *info;
static lv_obj_t *save_label;
static uint16_t *pixels;
static uint16_t *scene_pixels;
static medve_game_drawer_t game_drawer;
static medve_game_hud_t game_hud;
static int cached_phase = -1;
static int64_t last_scene_us;
static pet_t pet;
static bool initialized;
static int64_t origin_us, epoch;
static int64_t action_end_us;
static int action; /* 0 idle, 1 greet, 2 eat, 3 play, 4 walk, 5 asleep, 6 tired */
static int preview_kind;
static int64_t preview_until_us;
static int play_count;
static medve_ryska_frame_t drawn = MEDVE_RYSKA_FRAME_COUNT;
static char displayed_info[64];
static char displayed_save[48];
static bool save_available, save_committed, save_corrupt, save_failed, dirty;
static int64_t last_save_us, dirty_since_us, next_retry_us;

static void update_save_label(void)
{
    const char *status = save_corrupt ? "Рыська: ошибка данных"
        : !save_available ? "Рыська: без NVS"
        : save_failed ? "Рыська: сбой записи"
        : dirty ? "Рыська: не сохранено"
        : !save_committed ? "Рыська: новая" : "Рыська: сохранено";
    if (strcmp(displayed_save, status) == 0) return;
    lv_label_set_text(save_label, status);
    strncpy(displayed_save, status, sizeof(displayed_save) - 1);
    displayed_save[sizeof(displayed_save) - 1] = '\0';
}

static void mark_changed(void)
{
    const int64_t now = esp_timer_get_time();
    if (!dirty) dirty_since_us = now;
    dirty = true;
}

/* Debounce flash writes: one checkpoint after 15s of changes, then a
 * five-minute heartbeat. Leaving the game tries immediately; a periodic
 * write failure backs off for 10s without clearing the in-memory state. */
static void save_checkpoint(int64_t now, bool force)
{
    if (!save_available || !dirty || (!force && now < next_retry_us))
        return;
    if (medve_ryska_nvs_save(&pet)) {
        dirty = false;
        save_failed = false;
        save_committed = true;
        last_save_us = now;
        next_retry_us = 0;
    } else {
        save_failed = true;
        next_retry_us = now + INT64_C(10000000);
    }
}


static void set_info(const char *text)
{
    if (strcmp(displayed_info, text) == 0) return;
    lv_label_set_text(info, text);
    strncpy(displayed_info, text, sizeof(displayed_info) - 1);
    displayed_info[sizeof(displayed_info) - 1] = '\0';
}

static void animate(int kind, int64_t duration_us, const char *description)
{
    action = kind;
    action_end_us = esp_timer_get_time() + duration_us;
    set_info(description);
    drawn = MEDVE_RYSKA_FRAME_COUNT;
}

static void on_stroke(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_STROKE);
    mark_changed();
    preview_until_us = 0; /* physical user input overrides visual preview */
    (void)medve_snn_lab_pet_event(MEDVE_SNN_PET_RYSKA,MEDVE_EVENT_CARINHO,esp_timer_get_time()/1000);
    animate(1, INT64_C(1500000), "Рыська мурлычет!");
}

static void on_feed(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_FEED);
    mark_changed();
    preview_until_us = 0; /* physical user input overrides visual preview */
    (void)medve_snn_lab_pet_event(MEDVE_SNN_PET_RYSKA,MEDVE_EVENT_COMIDA,esp_timer_get_time()/1000);
    animate(2, INT64_C(2100000), "Рыська кушает");
}

static void on_play(lv_event_t *event)
{
    (void)event;
    const int64_t now = esp_timer_get_time();
    const int64_t clock_s = epoch + (now - origin_us) / INT64_C(1000000);
    if (clock_s > pet.last) pet_update(&pet, clock_s, 0);
    preview_until_us = 0; /* physical user input overrides visual preview */
    medve_pip_care_result_t result;
    if (!medve_pip_care_apply(&pet, MEDVE_PIP_CARE_PLAY, &result)) return;
    if (!result.changed) {
        /* Do not persist, increment play count or train Cerebro for a refusal. */
        animate(result.asleep ? 5 : 6, INT64_C(1200000),
                result.asleep ? "Рыська спит" : "Рыська устала");
        return;
    }
    mark_changed();
    (void)medve_snn_lab_pet_event(MEDVE_SNN_PET_RYSKA, MEDVE_EVENT_JOGO_FIM,
                                  now / 1000);
    ++play_count;
    if (play_count % 3 == 0)
        animate(4, INT64_C(2100000), "Рыська гуляет");
    else animate(3, INT64_C(2100000), "Рыська прыгает!");
}

static void save_before_leave(void *context)
{
    (void)context;
    save_checkpoint(esp_timer_get_time(), true);
    update_save_label();
}

static void on_back(lv_event_t *event)
{
    (void)event;
    save_before_leave(NULL);
    medve_game_drawer_reset(&game_drawer);
    if (return_screen) {
        lv_obj_t *target=return_screen;
        return_screen=NULL;
        lv_screen_load(target);
    } else medve_zoo_ui_open();
}

static lv_obj_t *button(lv_obj_t *parent, const char *title,
                        int x, int y, int w, int h, lv_event_cb_t callback)
{
    lv_obj_t *o = lv_button_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_bg_color(o, lv_color_hex(0x0F766E), 0);
    lv_obj_t *label = lv_label_create(o);
    lv_obj_set_style_text_font(label, &medve_ru_font, 0);
    lv_label_set_text(label, title);
    medve_touch_caption(o,label,w);
    lv_obj_center(label);
    lv_obj_add_event_cb(o, callback, LV_EVENT_CLICKED, NULL);
    return o;
}

static medve_ryska_frame_t choose_frame(int64_t now)
{
    const int64_t elapsed = now - origin_us;
    const unsigned beat = (unsigned)(elapsed / INT64_C(260000));
    if (preview_until_us > now) {
        switch(preview_kind) {
        case 1: return RYSKA_GREETING;
        case 2: return (beat & 1u) ? RYSKA_JUMP_HIGH : RYSKA_JUMP_LOW;
        case 3: return (beat & 1u) ? RYSKA_WALK_LEFT : RYSKA_WALK_RIGHT;
        case 4: return RYSKA_ASLEEP;
        case 5: return RYSKA_SAD;
        case 6: return RYSKA_SURPRISED;
        default: return RYSKA_IDLE;
        }
    }
    if (action_end_us > now) {
        switch (action) {
        case 1: return RYSKA_GREETING;
        case 2: return (beat & 1u) ? RYSKA_EAT_OPEN : RYSKA_EAT_CLOSED;
        case 3: return (beat & 1u) ? RYSKA_JUMP_HIGH : RYSKA_JUMP_LOW;
        case 4: return (beat & 1u) ? RYSKA_WALK_LEFT : RYSKA_WALK_RIGHT;
        case 5: return RYSKA_ASLEEP;
        case 6: return RYSKA_SAD;
        default: break;
        }
    }
    if (pet.asleep) return RYSKA_ASLEEP;
    if (pet.food < 0.20f || pet.fun < 0.15f)
        return RYSKA_SAD;
    if (elapsed % INT64_C(4800000) < INT64_C(260000))
        return RYSKA_BLINK;
    return RYSKA_IDLE;
}

static void timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!initialized || lv_screen_active() != screen ||
        medve_game_drawer_busy(&game_drawer)) return;
    const int64_t now = esp_timer_get_time();
    const int64_t clock_s = epoch + (now - origin_us) / INT64_C(1000000);
    if (clock_s > pet.last) pet_update(&pet, clock_s, 0);
    if (save_available && save_committed && !dirty &&
        now - last_save_us >= INT64_C(300000000)) mark_changed();
    if (dirty && now - dirty_since_us >= INT64_C(15000000))
        save_checkpoint(now, false);
    update_save_label();
    medve_game_hud_update(&game_hud, &pet);
    if (preview_until_us && now >= preview_until_us) {
        preview_until_us=0;
        drawn=MEDVE_RYSKA_FRAME_COUNT;
        set_info(pet.asleep ? "Рыська спит" :
                 pet.food < 0.20f ? "Рыська голодна" :
                 pet.fun < 0.15f ? "Рыська скучает" : "Рыська рядом");
    }
    if (action && action_end_us <= now) {
        action = 0;
        set_info(pet.asleep ? "Рыська спит" :
                 pet.food < 0.20f ? "Рыська голодна" :
                 pet.fun < 0.15f ? "Рыська скучает" : "Рыська рядом");
    }
    const medve_ryska_frame_t frame = choose_frame(now);
    const medve_scene_phase_t phase = medve_scene_current();
    const bool bg_stale = scene_pixels &&
        (cached_phase != (int)phase ||
         now - last_scene_us >= INT64_C(400000));
    if (drawn == frame && !bg_stale) return;
    if (medve_ryska_render(pixels, RYSKA_W, RYSKA_H, frame)) {
        if (scene_pixels) {
            if (bg_stale && medve_scene_render(scene_pixels, RYSKA_W,
                                               RYSKA_H, phase,
                                               (uint32_t)(now / 1000))) {
                cached_phase = (int)phase;
                last_scene_us = now;
            }
            if (cached_phase == (int)phase)
                (void)medve_scene_compose(pixels, scene_pixels,
                                          RYSKA_W, RYSKA_H);
        }
        drawn = frame;
        lv_obj_invalidate(canvas);
    }
}

bool medve_ryska_screen_create(void)
{
    if (initialized) return true;
    pixels = heap_caps_calloc(RYSKA_W * RYSKA_H, sizeof(*pixels),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) {
        ESP_LOGE("medve_ryska", "Ryska canvas unavailable: insufficient PSRAM");
        return false;
    }
    origin_us = esp_timer_get_time();
    pet_init(&pet, INT64_C(1780000000), 0, UINT32_C(0x5259534B));
    const medve_ryska_save_status_t loaded =
        medve_ryska_nvs_load_status(&pet);
    save_available = loaded == MEDVE_RYSKA_SAVE_VALID ||
                     loaded == MEDVE_RYSKA_SAVE_EMPTY;
    save_corrupt = loaded == MEDVE_RYSKA_SAVE_INVALID;
    if (loaded == MEDVE_RYSKA_SAVE_VALID) {
        save_committed = true;
        ESP_LOGI("medve_ryska", "Restored CRC-validated independent Ryska NVS");
    } else if (loaded == MEDVE_RYSKA_SAVE_EMPTY) {
        mark_changed(); /* first checkpoint after 15s, or on first exit */
    } else if (save_corrupt) {
        ESP_LOGE("medve_ryska", "Corrupt Ryska state; refusing NVS writes");
    } else {
        ESP_LOGW("medve_ryska", "Ryska running without persistent saves");
    }
    epoch = pet.last;
    last_save_us = origin_us;

    scene_pixels = heap_caps_calloc(RYSKA_W * RYSKA_H, sizeof(*scene_pixels),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scene_pixels)
        ESP_LOGW("medve_ryska", "Landscape unavailable: black canvas");
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x111827), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xF8FAFC), 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(screen);
    lv_obj_set_style_text_font(title, &medve_ru_font, 0);
    save_label = title;
    update_save_label();
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_width(title, 300);
#else
    lv_obj_set_width(title, 194);
#endif
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 3, 0);

    canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(canvas, pixels, RYSKA_W, RYSKA_H,
                         LV_COLOR_FORMAT_RGB565);
    lv_obj_align(canvas, LV_ALIGN_TOP_MID, 0, 25);
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas, on_stroke, LV_EVENT_CLICKED, NULL);

    info = lv_label_create(screen);
    lv_obj_set_style_text_font(info, &medve_ru_font, 0);
    lv_obj_set_width(info, 224);
    lv_obj_set_style_text_align(info, LV_TEXT_ALIGN_CENTER, 0);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_width(info,344);
    lv_obj_set_style_text_font(info,MEDVE_TOUCH_FONT,0);
    lv_obj_set_style_text_align(info,LV_TEXT_ALIGN_CENTER,0);
    lv_label_set_long_mode(info,LV_LABEL_LONG_WRAP);
    lv_obj_align(info,LV_ALIGN_TOP_MID,0,208);
#else
    lv_obj_align(info, LV_ALIGN_TOP_MID, 0, 205);
#endif

    (void)medve_game_hud_create(&game_hud, screen);
    medve_game_hud_update(&game_hud, &pet);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    button(screen, "Гладить", 12, 309, 108, 58, on_stroke);
    button(screen, "Кормить", 130, 309, 108, 58, on_feed);
    button(screen, "Играть", 248, 309, 108, 58, on_play);
    button(screen, "К зверятам", 12, 377, 344, 58, on_back);
#else
    button(screen, "Гладить", 5, 256, 75, 32, on_stroke);
    button(screen, "Кормить", 83, 256, 75, 32, on_feed);
    button(screen, "Играть", 161, 256, 74, 32, on_play);
    button(screen, "К зверятам", 20, 290, 200, 28, on_back);
#endif

    if (!medve_game_drawer_create(&game_drawer, screen, save_before_leave, NULL))
        ESP_LOGW("medve_ryska", "Top game sheet could not be created");
    lv_label_set_text(info, "Рыська рядом");
    strncpy(displayed_info, "Рыська рядом", sizeof(displayed_info) - 1);
    lv_timer_create(timer_cb, 220, NULL);
    initialized = true;
    ESP_LOGI("medve_ryska",
             "Ryska original-art C preview created; independent NVS: %s",
             save_available ? "enabled" : "read-only/disabled");
    return true;
}

bool medve_ryska_screen_is_active(void)
{
    return initialized&&lv_screen_active()==screen;
}

void medve_ryska_screen_open_with_back(lv_obj_t *back_screen)
{
    if (!initialized) return;
    return_screen=back_screen;
    medve_snn_lab_select_pet(MEDVE_SNN_PET_RYSKA);
    preview_until_us=0;
    drawn = MEDVE_RYSKA_FRAME_COUNT;
    cached_phase = -1;
    medve_game_drawer_reset(&game_drawer);
    animate(1, INT64_C(1200000), "Рыська приветствует");
    lv_screen_load(screen);
}
void medve_ryska_screen_open(void)
{
    medve_ryska_screen_open_with_back(NULL);
}

/* Source Vida movement mapped to a closest ALREADY PORTED Ryska pose.
 * No update to pet_t, no NVS or audio work. One manual one-shot only. */
bool medve_ryska_screen_preview(const medve_snn_route_t *cue)
{
    if (!initialized || !cue) return false;
    switch(cue->pose) {
    case MEDVE_SNN_POSE_JUMP:
    case MEDVE_SNN_POSE_DANCE:
    case MEDVE_SNN_POSE_HAPPY: preview_kind=2;break;
    case MEDVE_SNN_POSE_WALK: preview_kind=3;break;
    case MEDVE_SNN_POSE_SLEEPY: preview_kind=4;break;
    case MEDVE_SNN_POSE_SAD: preview_kind=5;break;
    case MEDVE_SNN_POSE_SURPRISED:
    case MEDVE_SNN_POSE_DIZZY:
    case MEDVE_SNN_POSE_AFRAID: preview_kind=6;break;
    case MEDVE_SNN_POSE_CURIOUS:
    case MEDVE_SNN_POSE_LOVE:
    case MEDVE_SNN_POSE_SHY: preview_kind=1;break;
    default: preview_kind=0;break;
    }
    const char *phrase=cue->source_speech?cue->source_speech:cue->name;
    if(!phrase)phrase="...";
    char text[64];
    const char prefix[]="Нейро: ";
    size_t i=0;
    for(;i<sizeof(prefix)-1;++i)text[i]=prefix[i];
    while(*phrase&&*phrase!='|'&&i<sizeof(text)-1)
        text[i++]=*phrase++;
    text[i]='\0';
    action=0;
    action_end_us=0;
    preview_until_us=esp_timer_get_time()+
                     (int64_t)cue->duration_ms*1000;
    set_info(text);
    drawn=MEDVE_RYSKA_FRAME_COUNT;
    return true;
}

/* N4: render-only neural response; never calls pet_event/NVS/audio.
 * A user-initiated animation or the top game drawer takes priority. */
bool medve_ryska_screen_auto_preview(const medve_snn_route_t *cue)
{
    const int64_t now=esp_timer_get_time();
    if(!initialized||lv_screen_active()!=screen||
       medve_game_drawer_busy(&game_drawer)||
       action_end_us>now||preview_until_us>now)return false;
    return medve_ryska_screen_preview(cue);
}
void medve_ryska_screen_clear_neural_preview(void)
{
    preview_until_us=0;
    if(!initialized)return;
    drawn=MEDVE_RYSKA_FRAME_COUNT;
    set_info(pet.asleep ? "Рыська спит" :
             pet.food < 0.20f ? "Рыська голодна" :
             pet.fun < 0.15f ? "Рыська скучает" : "Рыська рядом");
}
