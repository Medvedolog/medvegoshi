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

extern const lv_font_t medve_ru_font;
static const char *TAG = "medve_pip_ui";

enum { FACE_W = 220, FACE_H = 176 };
static lv_obj_t *pip_page;
static lv_obj_t *canvas;
static lv_obj_t *mood_label;
static int displayed_mood = -1;
static char displayed_status[48];
static face_t face;
static pet_t pet;
static uint16_t *pixels;
static int64_t start_us;
static int64_t start_epoch;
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

static const char *mood_ru(int mood)
{
    switch (mood) {
    case PIP_HAPPY: case PIP_CONTENT: case PIP_COMFY: return "Пип доволен";
    case PIP_LOVE: return "Пип рад ласке";
    case PIP_SAD: case PIP_GLOOMY: return "Пип грустит";
    case PIP_SLEEPY: case PIP_ASLEEP: return "Пип хочет спать";
    case PIP_ANGRY: case PIP_ANNOYED: return "Пип сердится";
    case PIP_CURIOUS: case PIP_PUZZLED: case PIP_SURPRISED: return "Пип удивлён";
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

static void paint_face(int mood, float t)
{
    float look_x, look_y, blink;
    pip_face_motion(t, &look_x, &look_y, &blink);
    memset(pixels, 0, FACE_W * FACE_H * sizeof(*pixels));
    face.drawn[0].x2 = -1;
    face.drawn[1].x2 = -1;
    face.drawn[2].x2 = -1;
    face.drawn[3].x2 = -1;

    face.color = 0xffff;
    face.pupil_color = 0x18c3;
    face.heart_color = 0xfa2f;
    face.blush_color = 0xfbd4;
    face.water_color = 0xaedf;
    face.vein_color = 0xd9a7;
    face.shading = 0.0f;

    for (int i = 0; i < 2; i++) {
        eye_t *eye = &face.eye[i];
        memset(eye, 0, sizeof(*eye));
        eye->x = i ? 158.0f : 62.0f;
        eye->y = 87.0f;
        eye->w = 64.0f;
        eye->h = 92.0f;
        eye->depth = 36.0f;
        eye->yaw = i ? 0.12f : -0.12f;
        eye->pw = 0.35f;
        eye->ph = 0.37f;
        eye->glint = 1.0f;
        eye->look_x = look_x;
        eye->look_y = look_y;
        eye->wob_t = t + i * 0.3f;
        /* Mood-specific lids are applied below; the blink overlays them. */
        if (mood == PIP_LOVE) {
            eye->heart = 0.9f;
            eye->smile = 0.4f;
        } else if (mood == PIP_HAPPY || mood == PIP_CONTENT) {
            eye->smile = 0.45f;
        } else if (mood == PIP_SLEEPY || mood == PIP_ASLEEP) {
            eye->lid = 0.72f;
        } else if (mood == PIP_ANGRY || mood == PIP_ANNOYED) {
            eye->lid = 0.32f;
            eye->tilt = i ? -0.22f : 0.22f;
        } else if (mood == PIP_SURPRISED || mood == PIP_CURIOUS) {
            eye->h = 99.0f;
            eye->pw = 0.27f;
            eye->ph = 0.29f;
        } else if (mood == PIP_SAD || mood == PIP_GLOOMY) {
            eye->lid = 0.24f;
            eye->wet = 0.4f;
        }
        if (blink > eye->lid) eye->lid = blink;
    }

    (void)face_draw(&face, pixels, FACE_W, FACE_H);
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

static void timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!initialized || lv_screen_active() != pip_page) return;

    int64_t now = esp_timer_get_time();
    int64_t sim_now = start_epoch +
                      (now - start_us) / INT64_C(1000000);
    if (sim_now > pet.last) {
        pet_update(&pet, sim_now, 0);
    }
    /* Persist simulated time at most once per 5 minutes. */
    if (save_available && save_committed && !dirty &&
        now - last_save_us >= INT64_C(300000000)) mark_changed();
    if (dirty && now - dirty_since_us >= INT64_C(15000000))
        save_checkpoint(now, false);
    update_save_label();
    int mood = pet_mood(&pet, 0);
    if (reaction >= 0 && now < reaction_until_us) mood = reaction;
    else reaction = -1;
    if (mood != displayed_mood) {
        lv_label_set_text(mood_label, mood_ru(mood));
        displayed_mood = mood;
    }
    paint_face(mood, (float)((now - start_us) / INT64_C(1000000)));
}

static void on_pet(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_STROKE);
    mark_changed();
    (void)medve_audio_pip_enqueue(VOICE_LOVE);
    reaction = PIP_LOVE;
    reaction_until_us = esp_timer_get_time() + INT64_C(1800000);
}

static void on_feed(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_FEED);
    mark_changed();
    (void)medve_audio_pip_enqueue(VOICE_NOM);
    reaction = PIP_HAPPY;
    reaction_until_us = esp_timer_get_time() + INT64_C(1800000);
}

static void on_play(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_PLAY);
    mark_changed();
    (void)medve_audio_pip_enqueue(VOICE_HAPPY);
    reaction = PIP_HAPPY;
    reaction_until_us = esp_timer_get_time() + INT64_C(1800000);
}

static void on_face_tap(lv_event_t *event)
{
    (void)event;
    (void)pet_event(&pet, PET_POKE);
    mark_changed();
    (void)medve_audio_pip_enqueue(VOICE_POKE);
    reaction = PIP_SURPRISED;
    reaction_until_us = esp_timer_get_time() + INT64_C(900000);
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
    lv_obj_center(label);
    lv_obj_add_event_cb(b, action, LV_EVENT_CLICKED, NULL);
    return b;
}

static void back_cb(lv_event_t *event)
{
    /* app router explicitly returns HOME in native_ui.c */
    (void)event;
    extern void medve_ui_home(void);
    /* Exit should not be blocked by the periodic retry throttle.
     * A failed commit leaves the in-memory state dirty for a later retry. */
    save_checkpoint(esp_timer_get_time(), true);
    update_save_label();
    medve_ui_home();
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

    pip_page = screen;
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
    /* Existing prototype has no trusted RTC. Advance from last saved
       pet time, never jump using a fabricated wall-clock timestamp. */
    start_epoch = pet.last;
    last_save_us = start_us;

    lv_obj_t *title = lv_label_create(screen);
    save_label = title;
    update_save_label();
    lv_obj_set_style_text_font(title, &medve_ru_font, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(canvas, pixels, FACE_W, FACE_H,
                         LV_COLOR_FORMAT_RGB565);
    lv_obj_align(canvas, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(canvas, on_face_tap, LV_EVENT_CLICKED, NULL);

    mood_label = lv_label_create(screen);
    lv_obj_set_style_text_font(mood_label, &medve_ru_font, 0);
    lv_label_set_text(mood_label, "Пип наблюдает");
    lv_obj_align(mood_label, LV_ALIGN_TOP_MID, 0, 204);

    button(screen, "Ласка", 7, 226, 72, 37, on_pet);
    button(screen, "Кормить", 84, 226, 72, 37, on_feed);
    button(screen, "Играть", 161, 226, 72, 37, on_play);
    button(screen, "Назад", 20, 269, 200, 39, back_cb);

    lv_timer_create(timer_cb, 160, NULL);
    initialized = true;
    ESP_LOGI(TAG, "Original Pip face.c + pet.c LVGL preview ready, %u bytes PSRAM",
             (unsigned)(FACE_W * FACE_H * sizeof(*pixels)));
    return true;
}

void medve_pip_screen_open(void)
{
    if (initialized) lv_screen_load(pip_page);
}
