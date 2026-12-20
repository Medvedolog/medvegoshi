/*
 * MedveGoshi Native N2a: first real Pip face and pet-state screen.
 *
 * Uses unmodified MIT-licensed upstream Pip-KeyPet face.c and pet.c.
 * Original ESP-IDF LVGL UI has NOT been ported in full. This preview
 * persists state via NVS on the fresh layout and queues ES8311 audio.
 * A single LVGL task owns both face buffer and display flush.
 */
#include "pip_screen.h"

#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "face.h"
#include "moods.h"
#include "pet.h"
#include "voice.h"
#include "audio_es8311.h"
#include "pip_nvs.h"
#include "pip_mood_native.h"
#include "pip_care_native.h"
#include "pip_clock.h"
#include "zoo_wall_clock.h"
#include "pip_face_tap.h"
#include "pip_maze_screen.h"
#include "game_scene.h"
#include "game_drawer.h"
#include "game_hud.h"
#include "snn_lab.h"

#include "touch_layout.h"
static const char *TAG = "medve_pip_ui";

enum { FACE_W = 220, FACE_H = 176 };
static lv_obj_t *pip_page;
static lv_obj_t *canvas;
static medve_pip_face_tap_t face_tap;
static bool purr_queued;
static lv_obj_t *mood_label;
static lv_obj_t *bed_label;
static int displayed_bed=-1;
static lv_obj_t *return_screen;
static int displayed_mood = -1;
static char displayed_status[48];
static face_t face;
static pet_t pet;
static uint16_t *pixels;
static uint16_t *scene_pixels;
static medve_game_drawer_t game_drawer;
static medve_game_hud_t game_hud;
static int cached_phase = -1;
static int64_t last_scene_us;
static int64_t start_us;
static medve_pip_clock_t pip_clock;
static int64_t clock_checked_us=-1000000;
static int64_t last_save_us;
static int64_t dirty_since_us;
static int64_t next_retry_us;
static bool dirty;
static bool save_available;
static bool save_committed;
static bool save_failed;
static bool save_corrupt;
static lv_obj_t *save_label;
static bool initialized;
static int reaction = -1;
static int64_t reaction_until_us;
static int preview_mood = PIP_NEUTRAL;
static int64_t preview_until_us;

static const char *mood_ru(int mood)
{
    switch (mood) {
    case PIP_HAPPY: case PIP_CONTENT: case PIP_COMFY:
    case PIP_CHEEKY: case PIP_SMUG: case PIP_YES:
        return "Пип доволен";
    case PIP_LOVE: case PIP_SHY: return "Пип рад ласке";
    case PIP_SAD: case PIP_GLOOMY: case PIP_LONELY:
    case PIP_HURT: case PIP_DESPONDENT: return "Пип грустит";
    case PIP_SLEEPY: case PIP_ASLEEP: case PIP_TIRED:
    case PIP_EXHAUSTED: case PIP_BORED: return "Пип хочет спать";
    case PIP_ANGRY: case PIP_ANNOYED: case PIP_FURIOUS:
    case PIP_RAGE: case PIP_SWEARING: case PIP_INDIGNANT:
    case PIP_BELLIGERENT: case PIP_NO: return "Пип сердится";
    case PIP_CURIOUS: case PIP_PUZZLED: case PIP_SURPRISED:
    case PIP_AMAZED: case PIP_SKEPTICAL: case PIP_SUSPICIOUS:
        return "Пип удивлён";
    case PIP_SICK: case PIP_PINKEYE: case PIP_NAUSEOUS:
    case PIP_STONED: return "Пипу нехорошо";
    case PIP_AFRAID: case PIP_NERVOUS: case PIP_SHOCKED:
    case PIP_DISMAYED: case PIP_OUCH: return "Пип испугался";
    case PIP_DISGUSTED: case PIP_CYNICAL: return "Пип недоволен";
    case PIP_DIZZY: case PIP_DULL: return "Пип задумался";
    default: return "Пип наблюдает";
    }
}

/* Smooth shared gaze and a short close/open blink; render-only, no NVS writes.
 * This is a native UI transition layer, not the full upstream emotion engine.
 */
static float pip_smoothstep(float x)
{
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

static void pip_face_motion(float t, float *look_x, float *look_y,
                            float *blink)
{
    const float period = 3.2f;
    const float phase = t / period;
    const float step = floorf(phase);
    const float blend = pip_smoothstep(phase - step);
    const float x0 = 0.25f * sinf(step * 2.17f + 0.4f);
    const float x1 = 0.25f * sinf((step + 1.0f) * 2.17f + 0.4f);
    const float y0 = 0.16f * sinf(step * 1.43f + 1.1f);
    const float y1 = 0.16f * sinf((step + 1.0f) * 1.43f + 1.1f);
    *look_x = x0 + (x1 - x0) * blend;
    *look_y = y0 + (y1 - y0) * blend;

    const float blink_phase = fmodf(t, 5.2f);
    const float blink_duration = 0.32f;
    if (blink_phase < blink_duration) {
        const float half = blink_duration * 0.5f;
        const float distance = fabsf(blink_phase - half) / half;
        *blink = 0.94f * pip_smoothstep(1.0f - distance);
    } else {
        *blink = 0.0f;
    }
}

static bool face_initialized;

/* Smooth transitions between the ORIGINAL 46 upstream emotion targets.
 * The upstream 466px mood table is scaled by pip_mood_native.c;
 * only the pixel renderer and this animation state live in our LVGL task.
 */
static void paint_face(int mood, float t)
{
    float look_x, look_y, blink;
    pip_face_motion(t, &look_x, &look_y, &blink);
    if (!pet.asleep) (void)medve_pip_face_gaze(&face_tap,FACE_W,FACE_H,&look_x,&look_y);

    face_t target = {0};
    if (!medve_pip_mood_target(&target, mood, look_x, look_y, blink))
        return;

    if (!face_initialized) {
        face = target;
        face_initialized = true;
    } else {
        const float k = 0.36f; /* smooth changes over several LVGL frames */
        for (int i = 0; i < 2; i++) {
#define MIX(field) face.eye[i].field += (target.eye[i].field - face.eye[i].field) * k
            MIX(x); MIX(y); MIX(w); MIX(h); MIX(depth);
            MIX(yaw); MIX(pitch); MIX(roll); MIX(taper);
            MIX(lid); MIX(tilt); MIX(smile); MIX(look_x); MIX(look_y);
            MIX(pw); MIX(ph); MIX(square); MIX(heart); MIX(wobble);
            MIX(glint); MIX(spiral); MIX(veins); MIX(wet);
#undef MIX
        }
        face.color = target.color;
        face.pupil_color = target.pupil_color;
        face.heart_color = target.heart_color;
        face.blush_color = target.blush_color;
        face.water_color = target.water_color;
        face.vein_color = target.vein_color;
        face.shading = target.shading;
        face.blush += (target.blush - face.blush) * k;
    }
    for (int i = 0; i < 2; i++)
        face.eye[i].wob_t = t + i * 0.3f;

    memset(pixels, 0, FACE_W * FACE_H * sizeof(*pixels));
    for (int i = 0; i < 4; i++) face.drawn[i].x2 = -1;
    (void)face_draw(&face, pixels, FACE_W, FACE_H);
    /* Compose original-source day/night scenery only into unused canvas
       pixels. The C face remains untouched. Sky redraws at most 2.5 Hz. */
    if (scene_pixels) {
        const int64_t now = esp_timer_get_time();
        medve_scene_phase_t phase = medve_scene_current();
        if (cached_phase != (int)phase ||
            now - last_scene_us >= INT64_C(400000)) {
            if (medve_scene_render(scene_pixels, FACE_W, FACE_H, phase,
                                   (uint32_t)(now / 1000))) {
                cached_phase = (int)phase;
                last_scene_us = now;
            }
        }
        if (cached_phase == (int)phase)
            (void)medve_scene_compose(pixels, scene_pixels, FACE_W, FACE_H);
    }
    lv_obj_invalidate(canvas);
}

/* Coalesce rapid interactions into a checkpoint and flush when leaving.
 * A power interruption may lose up to 15 seconds of recent edits.
 */
static void save_checkpoint(int64_t now, bool force)
{
    if (!dirty || !save_available || (!force && now < next_retry_us)) return;
    if (medve_pip_nvs_save(&pet)) {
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

static void mark_changed(void)
{
    const int64_t now = esp_timer_get_time();
    if (!dirty) dirty_since_us = now;
    dirty = true;
}

static void update_save_label(void)
{
    const char *status = save_corrupt ? "Пип C - ошибка данных"
        : !save_available ? "Пип C - без NVS"
        : save_failed ? "Пип C - ошибка NVS" : dirty ? "Пип C - не сохранено"
        : !save_committed ? "Пип C - новый" : "Пип C - сохранено";
    /* Avoid invalidating the title on every 160ms animation tick. */
    if (strcmp(displayed_status, status) != 0) {
        lv_label_set_text(save_label, status);
        snprintf(displayed_status, sizeof(displayed_status), "%s", status);
    }
}

static void update_bed_label(void)
{
    if(!bed_label)return;
    const int sleeping=pet.asleep?1:0;
    if(displayed_bed!=sleeping){
        lv_label_set_text(bed_label,sleeping?"Будить":"Спать");
        displayed_bed=sleeping;
    }
}

/* True only when the genuine upstream pet.c state changed. Refused
 * play still shows the source's "No" reaction, but adds no reward or
 * unnecessary NVS write. */
static void settle_pip(int64_t now)
{
    /* User-set wall time controls local sleep/wake phase, not elapsed age.
     * With no validated wall clock keep the legacy relative timeline. */
    if(now-clock_checked_us>=INT64_C(1000000)) {
        const medve_zoo_wall_clock_t real=medve_zoo_wall_clock_read();
        (void)medve_pip_clock_align(&pip_clock,now,real.epoch!=0,real.hour,real.minute);
        clock_checked_us=now;
    }
    if(medve_pip_clock_advance(&pip_clock,&pet,now))mark_changed();
}

static bool care_action(medve_pip_care_action_t action,int64_t hold_us)
{
    settle_pip(esp_timer_get_time());
    medve_pip_care_result_t effect;
    if(!medve_pip_care_apply(&pet,action,&effect))return false;
    if(effect.changed)mark_changed();
    preview_until_us=0; /* physical interaction overrides neural preview */
    displayed_mood=-1;
    reaction=effect.mood;
    reaction_until_us=esp_timer_get_time()+hold_us;
    if(effect.voice>=0)(void)medve_audio_pip_enqueue(effect.voice);
    update_bed_label();
    return effect.changed;
}

static void timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!initialized || lv_screen_active() != pip_page ||
        medve_game_drawer_busy(&game_drawer)) {
        medve_pip_face_tap_cancel(&face_tap);
        return;
    }

    int64_t now = esp_timer_get_time();
    settle_pip(now);
    if (!pet.asleep) {
        const medve_pip_face_stroke_t gesture=medve_pip_face_stroke_frame(&face_tap,now);
        if (gesture.recent) {
            reaction=gesture.love?PIP_LOVE:PIP_HAPPY;
            reaction_until_us=now+(gesture.love?INT64_C(2500000):INT64_C(1000000));
            preview_until_us=0;
            if (gesture.stroke) {
                (void)pet_event(&pet,PET_STROKE);
                mark_changed();
                (void)medve_snn_lab_pet_event(MEDVE_SNN_PET_PIP,MEDVE_EVENT_CARINHO,now/1000);
            }
            /* One purr per contact instead of filling the asynchronous TX queue. */
            if (!purr_queued && !gesture.love) {
                purr_queued=true;
                (void)medve_audio_pip_enqueue(VOICE_PURR);
            }
        }
    } else if (face_tap.petting) {
        medve_pip_face_tap_cancel(&face_tap);
    }
    /* Persist simulated time at most once per 5 minutes. */
    if (save_available && save_committed && !dirty &&
        now - last_save_us >= INT64_C(300000000)) mark_changed();
    if (dirty && now - dirty_since_us >= INT64_C(15000000))
        save_checkpoint(now, false);
    update_save_label();
    medve_game_hud_update(&game_hud, &pet);
    update_bed_label();
    int mood = pet_mood(&pet, pip_clock.phase_minutes);
    if (reaction >= 0 && now < reaction_until_us) mood = reaction;
    else reaction = -1;
    if (preview_until_us && now >= preview_until_us) {
        preview_until_us = 0;
        displayed_mood = -1; /* restore source pet HUD label next frame */
    }
    if (preview_until_us > now) {
        mood = preview_mood;
        displayed_mood = mood; /* manual preview label set in UI callback */
    } else if (mood != displayed_mood) {
        lv_label_set_text(mood_label, mood_ru(mood));
        displayed_mood = mood;
    }
    paint_face(mood, (float)((now - start_us)/1000000.0));
}

static void on_pet(lv_event_t *event)
{
    (void)event;
    if(care_action(MEDVE_PIP_CARE_STROKE,INT64_C(1800000)))
        (void)medve_snn_lab_pet_event(
            MEDVE_SNN_PET_PIP,MEDVE_EVENT_CARINHO,
            esp_timer_get_time()/1000);
}

static void on_feed(lv_event_t *event)
{
    (void)event;
    if(care_action(MEDVE_PIP_CARE_FEED,INT64_C(1800000)))
        (void)medve_snn_lab_pet_event(
            MEDVE_SNN_PET_PIP,MEDVE_EVENT_COMIDA,
            esp_timer_get_time()/1000);
}

/* A completed maze stays a win even if Pip fell asleep or ran out of
 * energy while the player was solving it. Catch up before giving care. */
static medve_pip_maze_reward_t maze_won(void)
{
    const int64_t now=esp_timer_get_time();
    settle_pip(now);
    if(pet.asleep)return MEDVE_PIP_MAZE_REWARD_ASLEEP;
    if(!care_action(MEDVE_PIP_CARE_PLAY,INT64_C(1800000)))
        return MEDVE_PIP_MAZE_REWARD_TIRED;
    (void)medve_snn_lab_pet_event(
        MEDVE_SNN_PET_PIP,MEDVE_EVENT_JOGO_FIM,now/1000);
    return MEDVE_PIP_MAZE_REWARD_ACCEPTED;
}
static void on_play(lv_event_t *event)
{
    (void)event;
    settle_pip(esp_timer_get_time());
    if(pet.asleep){
        reaction=PIP_ASLEEP;
        reaction_until_us=esp_timer_get_time()+INT64_C(1200000);
        return;
    }
    if(pet.energy<pet_tune.play_tired){
        (void)care_action(MEDVE_PIP_CARE_PLAY,INT64_C(1800000));
        return;
    }
    /* No change to pet_t, NVS or SNN on launch or cancellation. */
    if(!medve_pip_maze_screen_open(
           pet.rng^(uint32_t)(esp_timer_get_time()/1000))){
        ESP_LOGW(TAG,"Source Pip maze unavailable: no game reward");
    }
}

static void on_face_tap(void)
{
    settle_pip(esp_timer_get_time());
    /* Standalone Pip-KeyPet treats the sleeping face tap only as wake.
     * It must not also poke or emit the optional lab's TOQUE event. */
    if(pet.asleep){
        if(care_action(MEDVE_PIP_CARE_WAKE,INT64_C(2500000))){
            save_checkpoint(esp_timer_get_time(),true);
            update_save_label();
        }
        return;
    }
    if(care_action(MEDVE_PIP_CARE_POKE,INT64_C(900000)))
        (void)medve_snn_lab_pet_event(
            MEDVE_SNN_PET_PIP,MEDVE_EVENT_TOQUE,
            esp_timer_get_time()/1000);
}

static void on_face_contact(lv_event_t *event)
{
    const lv_event_code_t code=lv_event_get_code(event);
    if (code==LV_EVENT_PRESS_LOST || code==LV_EVENT_SCREEN_UNLOAD_START ||
        lv_screen_active()!=pip_page || medve_game_drawer_busy(&game_drawer)) {
        medve_pip_face_tap_cancel(&face_tap);
        return;
    }
    const int64_t now=esp_timer_get_time();
    if (code==LV_EVENT_RELEASED) {
        if (medve_pip_face_tap_release(&face_tap,now)) on_face_tap();
    } else {
        lv_indev_t *input=lv_indev_active();
        if (!input || lv_indev_get_type(input)!=LV_INDEV_TYPE_POINTER) {
            medve_pip_face_tap_cancel(&face_tap);
            return;
        }
        lv_point_t p;
        lv_indev_get_point(input,&p);
        lv_area_t bounds;
        lv_obj_get_coords(canvas,&bounds);
        const int x=p.x-bounds.x1, y=p.y-bounds.y1;
        if (code==LV_EVENT_PRESSED) {
            purr_queued=false;
            medve_pip_face_tap_begin(&face_tap,now,x,y);
        } else if (code==LV_EVENT_PRESSING) {
            medve_pip_face_tap_move(&face_tap,now,x,y,FACE_W,FACE_H);
        }
    }
}

static void on_bed(lv_event_t *event)
{
    (void)event;
    if(care_action(MEDVE_PIP_CARE_BED_TOGGLE,INT64_C(1800000))){
        /* This is a genuine life-cycle transition (not a visual cue).
         * Match Python's save-on-sleep intent, but only on the already
         * verified fresh NVS layout. Invalid saves remain read-only. */
        save_checkpoint(esp_timer_get_time(),true);
        update_save_label();
    }
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y,
                        int w, int h, lv_event_cb_t action)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x0f766e), 0);
    lv_obj_t *label = lv_label_create(b);
    lv_obj_set_style_text_font(label, &medve_ru_font, 0);
    lv_label_set_text(label, text);
    medve_touch_caption(b,label,w);
    lv_obj_center(label);
    lv_obj_add_event_cb(b, action, LV_EVENT_CLICKED, NULL);
    return b;
}

static void save_before_leave(void *context)
{
    (void)context;
    const int64_t now=esp_timer_get_time();
    settle_pip(now);
    save_checkpoint(now, true);
    update_save_label();
}

static void back_cb(lv_event_t *event)
{
    /* app router explicitly returns HOME in native_ui.c */
    (void)event;
    extern void medve_ui_home(void);
    /* Exit should not be blocked by the periodic retry throttle.
     * A failed commit leaves the in-memory state dirty for a later retry. */
    save_before_leave(NULL);
    medve_game_drawer_reset(&game_drawer);
    if (return_screen) lv_screen_load(return_screen);
    else medve_ui_home();
}

bool medve_pip_screen_create(lv_obj_t *screen)
{
    if (!screen || initialized) return false;

    /* RGB565 canvas uses ~75 KiB of PSRAM. No extra full-screen framebuffer.
       Avoid starting an app with a half-created face if PSRAM is absent. */
    pixels = heap_caps_calloc(FACE_W * FACE_H, sizeof(*pixels),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) {
        ESP_LOGE(TAG, "Pip canvas unavailable: insufficient PSRAM");
        return false;
    }

    scene_pixels = heap_caps_calloc(FACE_W * FACE_H, sizeof(*scene_pixels),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scene_pixels)
        ESP_LOGW(TAG, "Landscape unavailable: Pip renders on black canvas");
    pip_page = screen;
    /* Absolute game coordinates must not inherit HOME's 8px padding.
       Disable page scrolling: the sheet sits at negative Y when closed. */
    lv_obj_set_style_pad_all(pip_page, 0, 0);
    lv_obj_remove_flag(pip_page, LV_OBJ_FLAG_SCROLLABLE);
    start_us = esp_timer_get_time();
    pet_init(&pet, INT64_C(1780000000), 0, UINT32_C(0x4D454456));
    const medve_pip_save_status_t load = medve_pip_nvs_load_status(&pet);
    save_corrupt = load == MEDVE_PIP_SAVE_INVALID;
    save_available = load == MEDVE_PIP_SAVE_VALID ||
                     load == MEDVE_PIP_SAVE_EMPTY;
    if (load == MEDVE_PIP_SAVE_VALID) {
        save_committed = true;
        ESP_LOGI(TAG, "Pip restored from CRC-validated NVS record");
    } else if (load == MEDVE_PIP_SAVE_EMPTY) {
        /* The missing key is known to be empty, so this is a safe first
           record. Never seed over an invalid or unreadable old record. */
        mark_changed();
    } else if (save_corrupt) {
        ESP_LOGE(TAG, "Pip save invalid: writes disabled to preserve old data");
    } else {
        ESP_LOGW(TAG, "Pip running without persistent saves");
    }
    /* Preserve the original MGP1 time domain. Never compare pet.last
       with Unix wall time, even when the owner sets a calendar date. */
    (void)medve_pip_clock_init(&pip_clock,start_us,pet.last);
    last_save_us = start_us;

    lv_obj_t *title = lv_label_create(screen);
    save_label = title;
    update_save_label();
    lv_obj_set_style_text_font(title, &medve_ru_font, 0);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_width(title, 300);
#else
    lv_obj_set_width(title, 194);
#endif
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 3, 0);

    canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(canvas, pixels, FACE_W, FACE_H,
                         LV_COLOR_FORMAT_RGB565);
    lv_obj_align(canvas, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas, on_face_contact, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(canvas, on_face_contact, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(canvas, on_face_contact, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(canvas, on_face_contact, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(pip_page, on_face_contact, LV_EVENT_SCREEN_UNLOAD_START, NULL);

    mood_label = lv_label_create(screen);
    lv_obj_set_style_text_font(mood_label, &medve_ru_font, 0);
    lv_label_set_text(mood_label, "Пип наблюдает");
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_width(mood_label,344);
    lv_obj_set_style_text_font(mood_label,MEDVE_TOUCH_FONT,0);
    lv_obj_set_style_text_align(mood_label,LV_TEXT_ALIGN_CENTER,0);
    lv_label_set_long_mode(mood_label,LV_LABEL_LONG_WRAP);
    lv_obj_align(mood_label,LV_ALIGN_TOP_MID,0,208);
#else
    lv_obj_align(mood_label, LV_ALIGN_TOP_MID, 0, 204);
#endif

    /* Four real C needs. "Health" is absent from pet_t and not faked. */
    (void)medve_game_hud_create(&game_hud, screen);
    medve_game_hud_update(&game_hud, &pet);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    button(screen, "Ласка", 12, 309, 102, 64, on_pet);
    button(screen, "Кормить", 124, 309, 103, 64, on_feed);
    button(screen, "Лабиринт", 237, 309, 119, 64, on_play);
    lv_obj_t *bed=button(screen, "Спать", 12, 381, 168, 64, on_bed);
    bed_label=lv_obj_get_child(bed,0);
    displayed_bed=-1;
    update_bed_label();
    button(screen, "Назад", 188, 381, 168, 64, back_cb);
#else
    button(screen, "Ласка", 7, 256, 72, 32, on_pet);
    button(screen, "Кормить", 84, 256, 72, 32, on_feed);
    button(screen, "Лабиринт", 161, 256, 72, 32, on_play);
    lv_obj_t *bed=button(screen, "Спать", 5, 290, 110, 28, on_bed);
    bed_label=lv_obj_get_child(bed,0);
    displayed_bed=-1;
    update_bed_label();
    button(screen, "Назад", 122, 290, 113, 28, back_cb);
#endif

    if (!medve_game_drawer_create(&game_drawer, screen, save_before_leave, NULL))
        ESP_LOGW(TAG, "Top game sheet could not be created");
    /* Original MIT Pip maze shares the Pip face PSRAM buffer. Neither
     * screen paints while the other screen is active. */
    if(!medve_pip_maze_screen_create(pixels,pip_page,maze_won))
        ESP_LOGW(TAG,"Original Pip maze screen unavailable");
    lv_timer_create(timer_cb, 160, NULL);
    initialized = true;
    ESP_LOGI(TAG, "Original Pip face.c + pet.c LVGL preview ready, %u bytes PSRAM",
             (unsigned)(FACE_W * FACE_H * sizeof(*pixels)));
    return true;
}

void medve_pip_screen_open_with_back(lv_obj_t *back_screen)
{
    if (!initialized) return;
    settle_pip(esp_timer_get_time());
    return_screen = back_screen;
    medve_pip_face_tap_cancel(&face_tap);
    medve_snn_lab_select_pet(MEDVE_SNN_PET_PIP);
    medve_game_drawer_reset(&game_drawer);
    preview_until_us=0;
    cached_phase = -1;
    lv_screen_load(pip_page);
}

void medve_pip_screen_open(void)
{
    medve_pip_screen_open_with_back(NULL);
}


/* Only the LVGL thread can call this manually authorized visual route.
 * The 46 real upstream Pip emotions are rendered without changing pet_t.
 * Original Vida movements (e.g. walking / jumping) are represented by
 * the closest existing Pip eye expression, NOT claimed as exact motion.
 */
bool medve_pip_screen_preview(const medve_snn_route_t *cue)
{
    if (!initialized || !cue || !mood_label) return false;
    switch (cue->pose) {
    case MEDVE_SNN_POSE_LOVE: preview_mood = PIP_LOVE; break;
    case MEDVE_SNN_POSE_AFRAID: preview_mood = PIP_AFRAID; break;
    case MEDVE_SNN_POSE_SLEEPY: preview_mood = PIP_SLEEPY; break;
    case MEDVE_SNN_POSE_SURPRISED: preview_mood = PIP_SURPRISED; break;
    case MEDVE_SNN_POSE_HAPPY:
    case MEDVE_SNN_POSE_DANCE:
    case MEDVE_SNN_POSE_JUMP: preview_mood = PIP_HAPPY; break;
    case MEDVE_SNN_POSE_DIZZY: preview_mood = PIP_DIZZY; break;
    case MEDVE_SNN_POSE_SHY: preview_mood = PIP_SHY; break;
    case MEDVE_SNN_POSE_SAD: preview_mood = PIP_SAD; break;
    case MEDVE_SNN_POSE_WALK:
    case MEDVE_SNN_POSE_CURIOUS: preview_mood = PIP_CURIOUS; break;
    default: preview_mood = PIP_NEUTRAL; break;
    }
    /* The source sometimes separates bubble lines with '|'. On 240px
       display HUD only the FIRST line is shown, without relocating bars. */
    const char *phrase=cue->source_speech?cue->source_speech:cue->name;
    if (!phrase) phrase="...";
    char text[65];
    const char prefix[]="Нейро: ";
    size_t i=0;
    for (;i<sizeof(prefix)-1;++i)text[i]=prefix[i];
    while (*phrase && *phrase!='|' && i<sizeof(text)-1)
        text[i++]=*phrase++;
    text[i]='\0';
    lv_label_set_text(mood_label,text);
    preview_until_us=esp_timer_get_time()+
                     (int64_t)cue->duration_ms*1000;
    displayed_mood=preview_mood;
    return true;
}

/* N4 experimental LVGL-owner-only visual output: never calls pet_event,
 * NVS or audio. A current owner interaction and open drawer take priority. */
bool medve_pip_screen_auto_preview(const medve_snn_route_t *cue)
{
    const int64_t now=esp_timer_get_time();
    if(!initialized||lv_screen_active()!=pip_page||
       medve_game_drawer_busy(&game_drawer)||
       reaction_until_us>now||preview_until_us>now)return false;
    return medve_pip_screen_preview(cue);
}
void medve_pip_screen_clear_neural_preview(void)
{
    preview_until_us=0;
    displayed_mood=-1;
    if(initialized&&mood_label)
        lv_label_set_text(mood_label,mood_ru(pet_mood(&pet,pip_clock.phase_minutes)));
}
