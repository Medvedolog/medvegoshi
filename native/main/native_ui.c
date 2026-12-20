/*
 * MedveGoshi Native N1c - native LVGL 9 HOME and ES3C28P touch bridge.
 *
 * One UI/flush owner; no Python, no parallel SPI transactions, no VFS writes.
 * Unported app entries are disabled intentionally instead of pretending
 * that Zoo/Pip/CatWalk have already been ported.
 */
#include "native_ui.h"
#include "arcade_screen.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "bench_heap.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "src/draw/sw/lv_draw_sw_utils.h"
#include "src/stdlib/lv_mem.h"

#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI
#include "amoled_v1_wifi.h"
#endif

#if CONFIG_MEDVE_NATIVE_AMOLED_V2
#include "board_amoled_v2.h"
#elif CONFIG_MEDVE_NATIVE_AMOLED_V1
#include "board_amoled_v1.h"
#else
#include "board_es3c28p.h"
#endif
#include "board_battery.h"
#include "board_sd_diag.h"
#include "pip_screen.h"
#include "zoo_ui.h"
#include "ryska_screen.h"
#include "native_storage.h"
#include "snn_lab.h"
#include "snn_expression.h"
#include "snn_action_route.h"
#include "snn_auto_gate.h"
#include "audio_es8311.h"
#include "voice.h"
#include "esp_timer.h"

#include "touch_layout.h"
static const char *TAG = "medve_lvgl";
#if !CONFIG_MEDVE_NATIVE_AMOLED
static spi_device_handle_t lcd;
#endif
static i2c_master_dev_handle_t ts;
static lv_obj_t *screen_home;
static lv_obj_t *screen_diag;
static lv_obj_t *screen_pip;
#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING
static lv_obj_t *screen_storage;
static lv_obj_t *storage_label;
static lv_obj_t *storage_confirm_button;
static bool storage_armed;
#endif
#if !CONFIG_MEDVE_NATIVE_SNN_LAB
static bool diag_touch_mode,diag_touch_down,diag_touch_mirror;
static int32_t diag_touch_x,diag_touch_y;
#endif
#if CONFIG_MEDVE_NATIVE_SNN_LAB
static lv_obj_t *label_diag;
static lv_obj_t *lab_label;
static lv_obj_t *lab_button;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
static lv_obj_t *lab_mic_button;
static bool lab_mic_enabled; /* request accepted, not a hardware result */
static int64_t lab_mic_enabled_ms;
#endif
static medve_snn_lab_result_t lab_latest;
static medve_snn_route_gate_t lab_route_gate;
static bool lab_has_latest;
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
static bool lab_auto_enabled;
static lv_obj_t *lab_auto_button;
static medve_snn_auto_gate_t lab_auto_gate;
#endif
#endif
static uint32_t flushes;
static uint32_t flush_pixels;
static uint32_t touch_reads_failed;
static uint32_t touch_reads_ok;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
/* Only LVGL/owner reads timestamps and numeric PCM measurements.
 * Raw microphone samples NEVER leave the audio owner's task stack. */
static void mic_lab_poll(int64_t now_ms)
{
    if(!lab_mic_enabled||!medve_snn_lab_active())return;
    medve_audio_mic_snapshot_t reading;
    if(medve_audio_mic_latest(now_ms,&reading))
        medve_snn_lab_set_sound(reading.level,reading.sample_ms);
}
#else
static inline void mic_lab_poll(int64_t now_ms){(void)now_ms;}
#endif
#if CONFIG_MEDVE_NATIVE_BATTERY_ADC_LAB
static bool battery_init_attempted;
static bool battery_ready;
static int64_t battery_last_poll=-1;
static void battery_poll(int64_t now_ms)
{
    if(!medve_snn_lab_active())return;
    if(battery_last_poll>=0 && now_ms>=battery_last_poll &&
       now_ms-battery_last_poll<5000)return;
    battery_last_poll=now_ms;
    if(!battery_init_attempted){
        battery_init_attempted=true;
        battery_ready=medve_board_battery_init();
    }
    medve_board_battery_t reading;
    if(battery_ready&&medve_board_battery_read(&reading)&&
       reading.calibrated)
        medve_snn_lab_set_voltage(reading.millivolts,now_ms);
}
#else
static inline void battery_poll(int64_t now_ms){(void)now_ms;}
#endif

#if CONFIG_MEDVE_NATIVE_ZOO_SPEAKER_BENCH
#include "zoo_perf.h"
static medve_zoo_perf_t zoo_perf;

static bool perf_segment(int64_t now)
{
    return medve_perf_segment(&zoo_perf,medve_zoo_game_perf_mode(),now);
}
void medve_zoo_perf_painted(int64_t begin)
{
    const int64_t now=esp_timer_get_time();
    if(perf_segment(begin)) (void)medve_perf_record(&zoo_perf.paint,begin,now);
}
static void perf_panel(int64_t begin,uint64_t result_bytes)
{
    const int64_t now=esp_timer_get_time();
    if(!perf_segment(begin))return;
    if(!result_bytes) {++zoo_perf.panel_errors;return;}
    (void)medve_perf_record(&zoo_perf.panel,begin,now);
    zoo_perf.panel_bytes+=result_bytes;
}
static void perf_touch(int64_t begin,bool okay)
{
    const int64_t now=esp_timer_get_time();
    if(!perf_segment(begin))return;
    if(!okay) {++zoo_perf.touch_errors;return;}
    (void)medve_perf_record(&zoo_perf.touch,begin,now);
}
static void perf_log(void)
{
    const int64_t now=esp_timer_get_time();
    if(!perf_segment(now) || now-zoo_perf.began<MEDVE_ZOO_PERF_WINDOW_US)return;
    const char *mode=zoo_perf.mode==MEDVE_ZOO_PERF_EXPLORE?"explore":
                     zoo_perf.mode==MEDVE_ZOO_PERF_COMPANION?"companion":"care";
    ESP_LOGI(TAG,"ZOO_PERF mode=%s elapsed_us=%lld paints=%lu paint_p50_le_us=%lu paint_p95_le_us=%lu paint_max_us=%lu",
        mode,(long long)(now-zoo_perf.began),(unsigned long)zoo_perf.paint.n,
        (unsigned long)medve_perf_quantile_bound(&zoo_perf.paint,50),
        (unsigned long)medve_perf_quantile_bound(&zoo_perf.paint,95),(unsigned long)zoo_perf.paint.max_us);
    ESP_LOGI(TAG,"ZOO_IO lcd_chunks=%lu lcd_bytes=%llu lcd_total_us=%llu lcd_errors=%lu touch_ok=%lu touch_p95_le_us=%lu touch_errors=%lu",
        (unsigned long)zoo_perf.panel.n,(unsigned long long)zoo_perf.panel_bytes,
        (unsigned long long)zoo_perf.panel.total_us,(unsigned long)zoo_perf.panel_errors,
        (unsigned long)zoo_perf.touch.n,(unsigned long)medve_perf_quantile_bound(&zoo_perf.touch,95),
        (unsigned long)zoo_perf.touch_errors);
    zoo_perf=(medve_zoo_perf_t){.mode=zoo_perf.mode,.began=esp_timer_get_time()};
}
#define BENCH_IO_START() const int64_t measured_begin=esp_timer_get_time()
#define BENCH_LCD_DONE(bytes) perf_panel(measured_begin,(bytes))
#define BENCH_TOUCH_DONE(okay) perf_touch(measured_begin,(okay))
#else
#define BENCH_IO_START() ((void)0)
#define BENCH_LCD_DONE(bytes) ((void)0)
#define BENCH_TOUCH_DONE(okay) ((void)0)
#define perf_log() ((void)0)
#endif

#if !CONFIG_MEDVE_NATIVE_AMOLED
/* Kept local: app_main still owns the original LCD initialization. */
static esp_err_t send_cmd(uint8_t command)
{
    gpio_set_level(BOARD_LCD_DC, 0);
    spi_transaction_t t = {.length = 8, .flags = SPI_TRANS_USE_TXDATA};
    t.tx_data[0] = command;
    return spi_device_polling_transmit(lcd, &t);
}

static esp_err_t send_param4(const uint8_t *bytes, size_t count)
{
    if (count > 4) return ESP_ERR_INVALID_SIZE;
    gpio_set_level(BOARD_LCD_DC, 1);
    spi_transaction_t t = {.length = 8 * count, .flags = SPI_TRANS_USE_TXDATA};
    memcpy(t.tx_data, bytes, count);
    return spi_device_polling_transmit(lcd, &t);
}

#endif

#if CONFIG_MEDVE_NATIVE_AMOLED
static void amoled_v1_rounder(lv_event_t *event)
{
    lv_area_t *area = lv_event_get_param(event);
    /* LVGL 9.3 also raises this event for a synthetic max-row probe, so
       narrow partial strips are rounded down to an even capacity by LVGL. */
    medve_v1_round_area(&area->x1,&area->y1,&area->x2,&area->y2);
}
#endif

static void display_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixel_map)
{
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;
    const uint32_t pixels = (uint32_t)(w * h);
#if CONFIG_MEDVE_NATIVE_AMOLED
    BENCH_IO_START();
    esp_err_t result = ESP_ERR_INVALID_ARG;
    if (medve_v1_window_valid(area->x1,area->y1,area->x2,area->y2)) {
        lv_draw_sw_rgb565_swap(pixel_map,pixels);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        result=medve_v2_flush(area->x1,area->y1,area->x2,area->y2,pixel_map);
#else
        result=medve_v1_flush(area->x1,area->y1,area->x2,area->y2,pixel_map);
#endif
    }
#else
    const uint8_t column[] = {
        (uint8_t)(area->x1 >> 8), (uint8_t)area->x1,
        (uint8_t)(area->x2 >> 8), (uint8_t)area->x2
    };
    const uint8_t row[] = {
        (uint8_t)(area->y1 >> 8), (uint8_t)area->y1,
        (uint8_t)(area->y2 >> 8), (uint8_t)area->y2
    };
    BENCH_IO_START();
    esp_err_t result = send_cmd(0x2A);
    if (result == ESP_OK) result = send_param4(column, sizeof(column));
    if (result == ESP_OK) result = send_cmd(0x2B);
    if (result == ESP_OK) result = send_param4(row, sizeof(row));
    if (result == ESP_OK) result = send_cmd(0x2C);
    if (result == ESP_OK) {
        /* LVGL buffers hold little-endian 565, ILI9341 receives MSB first. */
        lv_draw_sw_rgb565_swap(pixel_map, pixels);
        gpio_set_level(BOARD_LCD_DC, 1);
        spi_transaction_t t = {0};
        t.tx_buffer = pixel_map;
        t.length = pixels * 16;
        result = spi_device_polling_transmit(lcd, &t);
    }
#endif
    BENCH_LCD_DONE(result==ESP_OK?(uint64_t)pixels*2:0);
    if (result == ESP_OK) {
        ++flushes;
        flush_pixels += pixels;
    } else {
        ESP_LOGE(TAG, "LCD flush failed: %s", esp_err_to_name(result));
    }
    lv_display_flush_ready(disp);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->state = LV_INDEV_STATE_RELEASED;
    int32_t x = 0, y = 0;
    if (!ts) goto report;
    uint8_t reg = 0x02;
    uint8_t raw[5] = {0};
    BENCH_IO_START();
    esp_err_t err = i2c_master_transmit_receive(ts, &reg, 1, raw,
                                                 sizeof(raw), 60);
    BENCH_TOUCH_DONE(err==ESP_OK);
    if (err != ESP_OK) {
        ++touch_reads_failed;
        goto report;
    }
    ++touch_reads_ok;
#if CONFIG_MEDVE_NATIVE_AMOLED
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    if (!medve_v2_contact(raw,&x,&y)) goto report;
#else
    if (!medve_v1_contact(raw,&x,&y)) goto report;
#endif
    if(diag_touch_mode && diag_touch_mirror)
        x=BOARD_LCD_WIDTH-1-x;
#else
    uint8_t count = raw[0] & 15;
    uint8_t event = raw[1] >> 6;
    if (count != 1 || (event != 0 && event != 2)) goto report;
    x = ((raw[1] & 15) << 8) | raw[2];
    y = ((raw[3] & 15) << 8) | raw[4];
    /* Board reference TOUCH_MIRROR_X true; verify on real hardware. */
#if !CONFIG_MEDVE_NATIVE_SNN_LAB
    if(!diag_touch_mode || !diag_touch_mirror)
#endif
        x = BOARD_LCD_WIDTH - 1 - x;
#endif
    if (x < 0 || x >= BOARD_LCD_WIDTH || y < 0 || y >= BOARD_LCD_HEIGHT)
        goto report;
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = x;
    data->point.y = y;
report: {
#if !CONFIG_MEDVE_NATIVE_SNN_LAB
    if(diag_touch_mode) {
        diag_touch_down=data->state==LV_INDEV_STATE_PRESSED;
        if(diag_touch_down) {diag_touch_x=x;diag_touch_y=y;}
    }
#endif
    /* Same LVGL task reads FT6336 and records contacts; no concurrent
       I2C bus reads. The neural worker gets a COPY through its queue. */
    medve_snn_pet_source_t visible_pet=MEDVE_SNN_PET_NONE;
#if CONFIG_MEDVE_NATIVE_SNN_DUAL_PET_LAB
    if(screen_pip&&lv_screen_active()==screen_pip)
        visible_pet=MEDVE_SNN_PET_PIP;
    else if(medve_ryska_screen_is_active())
        visible_pet=MEDVE_SNN_PET_RYSKA;
#endif
    medve_snn_lab_touch(visible_pet,data->state==LV_INDEV_STATE_PRESSED,
                         x,y,esp_timer_get_time()/1000);
}
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int width)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, &medve_ru_font, 0);
    lv_label_set_text(label, text);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

void medve_ui_home(void)
{
    lv_screen_load(screen_home);
}

static void pip_cb(lv_event_t *event)
{
    (void)event;
    medve_pip_screen_open();
}

static void zoo_cb(lv_event_t *event)
{
    (void)event;
    medve_zoo_ui_open();
}

static void back_cb(lv_event_t *event)
{
    (void)event;
    medve_ui_home();
}

static void arcade_cb(lv_event_t *event)
{
    (void)event;
    medve_arcade_open(screen_home);
}
#if CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI
static void wifi_cb(lv_event_t *event)
{
    (void)event;
    medve_v1_wifi_open(screen_home);
}
#endif
static void diag_cb(lv_event_t *event)
{
    (void)event;
    lv_screen_load(screen_diag);
}

#if CONFIG_MEDVE_NATIVE_SNN_LAB
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static int lab_pip_voice(medve_snn_voice_t voice)
{
    switch(voice) {
    case MEDVE_SNN_VOICE_POKE: return VOICE_POKE;
    case MEDVE_SNN_VOICE_HAPPY: return VOICE_HAPPY;
    case MEDVE_SNN_VOICE_SAD: return VOICE_SAD;
    case MEDVE_SNN_VOICE_OH: return VOICE_OH;
    case MEDVE_SNN_VOICE_LOVE: return VOICE_LOVE;
    case MEDVE_SNN_VOICE_NOM: return VOICE_NOM;
    case MEDVE_SNN_VOICE_YAWN: return VOICE_YAWN;
    case MEDVE_SNN_VOICE_TICK: return VOICE_TICK;
    default: return -1;
    }
}
#endif
static void lab_manual_preview(bool ryska, bool explicit_audio_click)
{
    if(!lab_has_latest){
        lv_label_set_text(lab_label,"Нет решения нейросети.\n"
                          "Включите тест и дождитесь одного такта.");
        return;
    }
    const int64_t now=esp_timer_get_time()/1000;
    medve_snn_route_t cue;
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    const bool audio_allowed=explicit_audio_click;
#else
    (void)explicit_audio_click;
    const bool audio_allowed=false;
#endif
    if(!medve_snn_route_prepare(
         &lab_route_gate,lab_latest.action,lab_latest.timestamp_ms,
         now,medve_snn_lab_active()&&!medve_snn_lab_failed(),
         true,audio_allowed,&cue)){
        lv_label_set_text(lab_label,
            "Отказ: мозг на паузе, решение устарело\n"
            "или повторный показ слишком рано.");
        return;
    }
    if(ryska){
        medve_ryska_screen_open_with_back(screen_diag);
        if(!medve_ryska_screen_preview(&cue)){
            lv_screen_load(screen_diag);
            lv_label_set_text(lab_label,"Рыська не инициализирована.");
        }
    }else{
        medve_pip_screen_open_with_back(screen_diag);
        if(!medve_pip_screen_preview(&cue)){
            lv_screen_load(screen_diag);
            lv_label_set_text(lab_label,"Пип не инициализирован.");
            return;
        }
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
        if(audio_allowed){
            const int sound=lab_pip_voice(cue.voice);
            if(sound>=0)(void)medve_audio_pip_enqueue(sound);
        }
#endif
    }
}
static void lab_preview_pip_cb(lv_event_t *event)
{
    (void)event;
    lab_manual_preview(false,false);
}
static void lab_preview_ryska_cb(lv_event_t *event)
{
    (void)event;
    lab_manual_preview(true,false);
}
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static void lab_preview_sound_cb(lv_event_t *event)
{
    (void)event;
    lab_manual_preview(false,true);
}
#endif
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
static void lab_auto_cb(lv_event_t *event)
{
    (void)event;
    if(!medve_snn_lab_active()||medve_snn_lab_failed())return;
    if(lab_auto_enabled){
        lab_auto_enabled=false;
        medve_pip_screen_clear_neural_preview();
        medve_ryska_screen_clear_neural_preview();
        lv_label_set_text(lab_label,
            "Теневой LAB.\nАвтоматические реакции выключены.");
        lv_label_set_text(lv_obj_get_child(lab_auto_button,0),
                          "Авто-мимика: выкл");
    }else{
        /* Require a NEW actual owner event after the click. */
        medve_snn_auto_gate_start(&lab_auto_gate,
                                  esp_timer_get_time()/1000);
        lab_auto_enabled=true;
        lv_label_set_text(lab_label,
            "Авто-мимика по касанию: ВКЛ.\n"
            "Только короткие позы.\n"
            "Нет автозвука и записи.\n"
            "Батарея и часы условные.");
        lv_label_set_text(lv_obj_get_child(lab_auto_button,0),
                          "Авто-мимика: стоп");
    }
}
#endif
#if CONFIG_MEDVE_NATIVE_MIC_LAB
static void lab_mic_stop(void)
{
    if(lab_mic_enabled)(void)medve_audio_mic_request(false);
    lab_mic_enabled=false;
    medve_snn_lab_clear_sound();
    lv_label_set_text(lv_obj_get_child(lab_mic_button,0),
                      "Включить микрофон");
}

static void lab_mic_cb(lv_event_t *event)
{
    (void)event;
    if(!medve_snn_lab_active()||medve_snn_lab_failed())return;
    if(lab_mic_enabled){
        lab_mic_stop();
        lv_label_set_text(lab_label,"Микрофон выключен.");
    }else{
        /* The Brain Start button never grants microphone consent. */
        const int64_t now_ms=esp_timer_get_time()/1000;
        if(!medve_audio_mic_request(true)){
            lv_label_set_text(lab_label,"Микрофон недоступен.");
            return;
        }
        lab_mic_enabled_ms=now_ms;
        lab_mic_enabled=true;
        lv_label_set_text(lv_obj_get_child(lab_mic_button,0),
                          "Выключить микрофон");
        lv_label_set_text(lab_label,"Микрофон: только уровень, без записи.");
    }
}
#endif

static void lab_toggle_cb(lv_event_t *event)
{
    (void)event;
    if(medve_snn_lab_active()){
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        lab_mic_stop();
        lv_obj_add_state(lab_mic_button,LV_STATE_DISABLED);
#endif
        medve_snn_lab_pause();
        lab_has_latest=false;
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
        lab_auto_enabled=false;
        medve_pip_screen_clear_neural_preview();
        medve_ryska_screen_clear_neural_preview();
        lv_label_set_text(lv_obj_get_child(lab_auto_button,0),
                          "Авто-мимика: выкл");
        lv_obj_add_state(lab_auto_button,LV_STATE_DISABLED);
#endif
        lv_label_set_text(lab_label,
            "Пауза. Весы остаются в PSRAM.\nFlash не изменена.");
        lv_label_set_text(lv_obj_get_child(lab_button,0),"Продолжить тест");
    }else{
        const bool ok=medve_snn_lab_start();
        if(ok){
            lab_has_latest=false;
            medve_snn_route_gate_init(&lab_route_gate);
#if CONFIG_MEDVE_NATIVE_MIC_LAB
            lab_mic_stop();
            lv_obj_remove_state(lab_mic_button,LV_STATE_DISABLED);
#endif
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
            lab_auto_enabled=false;
            lv_label_set_text(lv_obj_get_child(lab_auto_button,0),
                              "Авто-мимика: выкл");
            lv_obj_remove_state(lab_auto_button,LV_STATE_DISABLED);
#endif
        }
        lv_label_set_text(lab_label,ok
            ? "Теневой LAB. Тач FT6336.\n"
              "Аккум: GPIO9 (мВ); часы uptime.\n"
              "Микрофон выключен.\n"
              "RTC/IMU нет; автозвук выключен."
            : "Отказ: PSRAM или очередь.\nСохранения не изменены.");
        if(ok)lv_label_set_text(lv_obj_get_child(lab_button,0),"Пауза теста");
    }
}
static void lab_poll(void)
{
    medve_snn_lab_result_t result;
    /* All LVGL and optional voice QUEUE calls happen only on this task.
       Worker only publishes a copied result, never GUI or ESP peripherals. */
    const bool show_diag=lv_screen_active()==screen_diag;
    while(medve_snn_lab_take(&result)){
        lab_has_latest=result.ok;
        if(result.ok)lab_latest=result;
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
        if(result.ok&&lab_auto_enabled&&medve_snn_lab_active()&&
           !medve_snn_lab_failed()){
            /* Commit only when a game screen actually accepted this cue.
             * Worker cannot touch LVGL, pet_t, flash or audio. */
            const int64_t now_ms=esp_timer_get_time()/1000;
            medve_snn_auto_gate_t candidate=lab_auto_gate;
            medve_snn_route_t cue;
            if(result.pet==MEDVE_SNN_PET_PIP &&
               medve_snn_auto_prepare(
                   &candidate,result.action,result.timestamp_ms,
                   medve_snn_lab_owner_activity_ms_for(MEDVE_SNN_PET_PIP),
                   now_ms,true,true,&cue) &&
               medve_pip_screen_auto_preview(&cue)){
                lab_auto_gate=candidate;
            }else{
                /* Never render a Pip-triggered neural cue on Ryska.
                 * Recheck source identity for the other screen. */
                candidate=lab_auto_gate;
                if(result.pet==MEDVE_SNN_PET_RYSKA &&
                   medve_snn_auto_prepare(
                       &candidate,result.action,result.timestamp_ms,
                       medve_snn_lab_owner_activity_ms_for(MEDVE_SNN_PET_RYSKA),
                       now_ms,true,true,&cue) &&
                   medve_ryska_screen_auto_preview(&cue))
                    lab_auto_gate=candidate;
            }
        }
#endif
        if(show_diag){
        char label[768];
        char battery_label[96];
        char mic_label[96];
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        if(!lab_mic_enabled)
            snprintf(mic_label,sizeof(mic_label),"выкл");
        else if(result.microphone_real&&result.timestamp_ms>=lab_mic_enabled_ms)
            snprintf(mic_label,sizeof(mic_label),
                     "PCM %u/100 (не дБ)",(unsigned)result.microphone_level);
        else
            snprintf(mic_label,sizeof(mic_label),"нет свежего PCM");
#else
        snprintf(mic_label,sizeof(mic_label),"нет в сборке");
#endif
        if(result.battery_voltage_real){
            const unsigned v=(unsigned)result.battery_voltage_mv;
            snprintf(battery_label,sizeof(battery_label),
                     "%u.%03u В, процент неизвестен",v/1000,v%1000);
        }else{
            snprintf(battery_label,sizeof(battery_label),
                     "нет калиброванного замера");
        }
        const char *pet_name=result.pet==MEDVE_SNN_PET_RYSKA
                            ?"Рыська":"Пип";
#if CONFIG_MEDVE_NATIVE_SNN_DUAL_PET_LAB
        const char *brain_mode="отдельная PSRAM";
#else
        const char *brain_mode="общий LAB";
#endif
        medve_snn_expression_t expr;
        const bool mapped=medve_snn_expression_get(result.action,&expr);
        snprintf(label,sizeof(label),
                 "#%u %s\n%s\n"
                 "Питомец: %s (%s)\n"
                 "Мозг: %lu мкс | ср %lu\n"
                 "P95 %lu | пик %lu мкс\n"
                 "PSRAM: %lu КБ свободно\n"
                 "Крупный блок: %lu КБ\n"
                 "SNN: %lu КБ | стек: %lu Б\n"
                 "Всего: %lu; бюджет пропущен: %lu\n"
                 "Сенсоры: FT6336; часы uptime\n"
                 "Аккум: %s\n"
                 "Микрофон: %s; IMU/RTC: нет\n"
                 "Автозвук/автозапись: выкл",
                 (unsigned)result.action,
                 mapped?expr.name:"неизвестно",
                 mapped&&expr.speech?expr.speech:
                     mapped&&expr.movement?expr.movement:"...",
                 pet_name,
                 brain_mode,
                 (unsigned long)result.elapsed_us,
                 (unsigned long)result.mean_us,
                 (unsigned long)result.p95_us,
                 (unsigned long)result.worst_us,
                 (unsigned long)(result.psram_free_bytes/1024u),
                 (unsigned long)(result.psram_largest_block/1024u),
                 (unsigned long)(result.psram_bytes/1024u),
                 (unsigned long)result.stack_free_bytes,
                 (unsigned long)result.completed,
                 (unsigned long)result.missed_budget,
                 battery_label,mic_label);
        lv_label_set_text(lab_label,result.ok?label:
                          "ОШИБКА / превышение 750 мс.\n"
                          "Нейрозадача остановлена.");
        }
    }
    if(medve_snn_lab_failed()){
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        lab_mic_stop();
        lv_obj_add_state(lab_mic_button,LV_STATE_DISABLED);
#endif
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
        if(lab_auto_enabled){
            lab_auto_enabled=false;
            medve_pip_screen_clear_neural_preview();
            medve_ryska_screen_clear_neural_preview();
        }
        lv_obj_add_state(lab_auto_button,LV_STATE_DISABLED);
#endif
        lv_label_set_text(lv_obj_get_child(lab_button,0),"Ошибка / стоп");
        lv_obj_add_state(lab_button,LV_STATE_DISABLED);
    }
}
#endif

#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING
static void storage_render(void)
{
    medve_storage_provision_state_t state = medve_storage_provision_state();
    const char *status;
    switch (state) {
    case MEDVE_STORAGE_BUSY:
        status = "Подготовка LittleFS…\nНе отключайте питание.";
        break;
    case MEDVE_STORAGE_READY:
        status = "LittleFS подготовлена.";
        break;
    case MEDVE_STORAGE_FAILED:
        status = "Подготовка не удалась.\nСм. USB-журнал.";
        break;
    default:
        status = medve_storage_is_mounted()
            ? "LittleFS уже смонтирована.\nПовторная инициализация запрещена."
            : "Создать хранилище?\nТолько для новой чистой Flash.\nДва нажатия для подтверждения.";
        break;
    }
    lv_label_set_text(storage_label, status);
    if (state == MEDVE_STORAGE_IDLE && !medve_storage_is_mounted())
        lv_obj_remove_state(storage_confirm_button, LV_STATE_DISABLED);
    else
        lv_obj_add_state(storage_confirm_button, LV_STATE_DISABLED);
}

static void storage_poll_cb(lv_timer_t *timer)
{
    if (medve_storage_provision_state() != MEDVE_STORAGE_BUSY) {
        storage_render();
        lv_timer_delete(timer);
    }
}

static void storage_confirm_cb(lv_event_t *event)
{
    (void)event;
    if (medve_storage_provision_state() != MEDVE_STORAGE_IDLE ||
        medve_storage_is_mounted()) return;
    if (!storage_armed) {
        storage_armed = true;
        lv_label_set_text(storage_label,
            "ВНИМАНИЕ: только новая Flash!\n"
            "Проверьте пустой раздел.\n"
            "Повторите нажатие.");
        return;
    }
    storage_armed = false;
    /* Reserve the UI completion poll before starting any flash operation. */
    lv_timer_t *timer = lv_timer_create(storage_poll_cb, 100, NULL);
    if (!timer || !medve_storage_provision_start(true)) {
        if (timer) lv_timer_delete(timer);
        storage_render();
        lv_label_set_text(storage_label,
            "Не удалось начать подготовку.\nПовторите оба нажатия.");
        return;
    }
    storage_render();
}

static void storage_cb(lv_event_t *event)
{
    (void)event;
    storage_armed = false;
    storage_render();
    lv_screen_load(screen_storage);
}
#endif

static lv_obj_t *make_page(void)
{
    lv_obj_t *page = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x111827), 0);
    lv_obj_set_style_text_color(page, lv_color_hex(0xf8fafc), 0);
    lv_obj_set_style_pad_all(page, 8, 0);
    lv_obj_set_style_border_width(page, 0, 0);
    return page;
}

static void add_menu_button(lv_obj_t *list, const char *text,
                            lv_event_cb_t callback, bool available)
{
    lv_obj_t *button = lv_button_create(list);
    lv_obj_set_width(button, lv_pct(100));
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_height(button, 72);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_PRESS_LOCK);
#else
    lv_obj_set_height(button, 37);
#endif
    lv_obj_set_style_radius(button, 7, 0);
    lv_obj_set_style_bg_color(button,
        available ? lv_color_hex(0x0f766e) : lv_color_hex(0x374151), 0);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_t *caption = make_label(button, text, 310);
    medve_touch_caption(button,caption,320);
#else
    make_label(button, text, 190);
#endif
    lv_obj_center(lv_obj_get_child(button, 0));
    if (available) {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_add_state(button, LV_STATE_DISABLED);
    }
}

#if !CONFIG_MEDVE_NATIVE_SNN_LAB
#include "board_diag_ui.inc"
#endif

static void create_pages(void)
{
    static const char *const labels[] = {
        "Пип Глазастик", "Мои зверята", "Игры",
        "Wi-Fi", "Диагностика", "Настройки",
    };
    screen_home = make_page();
    lv_obj_t *heading = make_label(screen_home, "MedveGoshi Native", 220);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t *list = lv_obj_create(screen_home);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_size(list, 342, 388);
    lv_obj_set_style_text_font(heading, MEDVE_TOUCH_FONT, 0);
    lv_obj_set_width(heading,342);
#elif CONFIG_MEDVE_NATIVE_AMOLED
    lv_obj_set_size(list, 304, 332);
#else
    lv_obj_set_size(list, 224, 251);
#endif
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x1f2937), 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 5, 0);
    lv_obj_set_style_pad_row(list, 5, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    screen_pip = make_page();
    const bool pip_ready = medve_pip_screen_create(screen_pip);
    if (!pip_ready) ESP_LOGW(TAG, "Pip preview disabled (no PSRAM)");
    const bool ryska_ready = medve_ryska_screen_create();
    const bool zoo_ready = medve_zoo_ui_create(pip_ready, ryska_ready);
    for (unsigned i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i) {
        if (i == 0) add_menu_button(list, labels[i], pip_cb, pip_ready);
        else if (i == 1) add_menu_button(list, labels[i], zoo_cb, zoo_ready);
        else if (i == 2) add_menu_button(list, labels[i], arcade_cb, true);
#if CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI
        else if (i == 3) add_menu_button(list, labels[i], wifi_cb, true);
#endif
        else add_menu_button(list, labels[i], diag_cb, i == 4);
    }
#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING
    add_menu_button(list, "Хранилище (новое)", storage_cb,
                    medve_storage_fresh_layout_valid());
    screen_storage = make_page();
    lv_obj_t *storage_title = make_label(screen_storage, "Хранилище", 220);
    lv_obj_align(storage_title, LV_ALIGN_TOP_MID, 0, 4);
    storage_label = make_label(screen_storage,
        "Только чистая Flash.\nБез автоформатирования.", 218);
    lv_obj_align(storage_label, LV_ALIGN_CENTER, 0, -30);
    storage_confirm_button = lv_button_create(screen_storage);
    lv_obj_set_size(storage_confirm_button, 205, 43);
    lv_obj_align(storage_confirm_button, LV_ALIGN_BOTTOM_MID, 0, -65);
    lv_obj_t *confirm_label = make_label(storage_confirm_button, "Подготовить", 190);
    lv_obj_center(confirm_label);
    lv_obj_add_event_cb(storage_confirm_button,
                        storage_confirm_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *storage_back = lv_button_create(screen_storage);
    lv_obj_set_size(storage_back, 205, 40);
    lv_obj_align(storage_back, LV_ALIGN_BOTTOM_MID, 0, -11);
    lv_obj_t *storage_back_label = make_label(storage_back, "Назад", 170);
    lv_obj_center(storage_back_label);
    lv_obj_add_event_cb(storage_back, back_cb, LV_EVENT_CLICKED, NULL);
#endif
#if CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
    const char *footer = medve_storage_is_mounted()
        ? "Хранилище готово" : "Хранилище недоступно";
#else
    const char *footer = "Native Zoo N2P";
#endif
    lv_obj_t *foot = make_label(screen_home, footer, 220);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -2);

    screen_diag = make_page();
#if CONFIG_MEDVE_NATIVE_SNN_LAB
    lv_obj_t *title = make_label(screen_diag, "Диагностика", 220);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 4);
    label_diag = make_label(screen_diag, "Нейро LAB · ES8311", 220);
    lv_obj_align(label_diag, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_t *lab_panel=lv_obj_create(screen_diag);
    lv_obj_set_size(lab_panel,224,184);
    lv_obj_align(lab_panel,LV_ALIGN_TOP_MID,0,76);
    lv_obj_set_scroll_dir(lab_panel,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(lab_panel,LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_flex_flow(lab_panel,LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(lab_panel,4,0);
    lv_obj_set_style_pad_row(lab_panel,4,0);
    lab_label=make_label(lab_panel,
        "Нейро LAB: выключен.\nОригинальный мозг seed=1.\n"
        "Часы uptime. Данные не сохраняются.",194);
    lab_button=lv_button_create(lab_panel);
    lv_obj_set_size(lab_button,194,36);
    lv_obj_set_style_bg_color(lab_button,lv_color_hex(0x9a3412),0);
    lv_obj_t *lab_caption=make_label(lab_button,"Включить тест мозга",190);
    lv_obj_center(lab_caption);
    lv_obj_add_event_cb(lab_button,lab_toggle_cb,LV_EVENT_CLICKED,NULL);
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    lab_mic_button=lv_button_create(lab_panel);
    lv_obj_set_size(lab_mic_button,194,36);
    lv_obj_t *mic_caption=make_label(lab_mic_button,"Включить микрофон",188);
    lv_obj_center(mic_caption);
    lv_obj_add_event_cb(lab_mic_button,lab_mic_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_add_state(lab_mic_button,LV_STATE_DISABLED);
#endif
#if CONFIG_MEDVE_NATIVE_SNN_VISUAL_AUTO
    lab_auto_button=lv_button_create(lab_panel);
    lv_obj_set_size(lab_auto_button,194,40);
    lv_obj_set_style_bg_color(lab_auto_button,lv_color_hex(0x9a3412),0);
    lv_obj_t *auto_caption=make_label(lab_auto_button,
                                     "Авто-мимика: выкл",188);
    lv_obj_center(auto_caption);
    lv_obj_add_event_cb(lab_auto_button,lab_auto_cb,
                        LV_EVENT_CLICKED,NULL);
    lv_obj_add_state(lab_auto_button,LV_STATE_DISABLED);
#endif
    lv_obj_t *pip_preview=lv_button_create(lab_panel);
    lv_obj_set_size(pip_preview,194,34);
    lv_obj_t *pip_caption=make_label(pip_preview,"Показать на Пипе (без звука)",188);
    lv_obj_center(pip_caption);
    lv_obj_add_event_cb(pip_preview,lab_preview_pip_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_t *ryska_preview=lv_button_create(lab_panel);
    lv_obj_set_size(ryska_preview,194,34);
    lv_obj_t *ryska_caption=make_label(ryska_preview,"Показать на Рыське",188);
    lv_obj_center(ryska_caption);
    lv_obj_add_event_cb(ryska_preview,lab_preview_ryska_cb,LV_EVENT_CLICKED,NULL);
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    lv_obj_t *sound_preview=lv_button_create(lab_panel);
    lv_obj_set_size(sound_preview,194,34);
    lv_obj_set_style_bg_color(sound_preview,lv_color_hex(0x9a3412),0);
    lv_obj_t *sound_caption=make_label(sound_preview,"Пип со звуком (разово)",188);
    lv_obj_center(sound_caption);
    lv_obj_add_event_cb(sound_preview,lab_preview_sound_cb,LV_EVENT_CLICKED,NULL);
#endif
    lv_obj_t *back = lv_button_create(screen_diag);
    lv_obj_set_size(back, 200, 43);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x0f766e), 0);
    lv_obj_t *back_label = make_label(back, "Назад", 170);
    lv_obj_center(back_label);
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
#else
    diag_pages();
#endif
    /* Pip is the welcoming character; HOME is one tap away.
       Fall back to the menu if the face canvas could not allocate. */
#if CONFIG_MEDVE_NATIVE_AMOLED
    lv_screen_load(screen_home);
#else
    if (pip_ready) medve_pip_screen_open();
    else lv_screen_load(screen_home);
#endif
}

void medve_native_ui_run(spi_device_handle_t spi,
                         i2c_master_dev_handle_t touch)
{
#if CONFIG_MEDVE_NATIVE_AMOLED
    (void)spi;
#else
    lcd = spi;
#endif
    ts = touch;
    lv_init();
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
#if LV_USE_STDLIB_MALLOC != LV_STDLIB_BUILTIN
#error "V2 LVGL PSRAM pool requires the built-in allocator"
#endif
    _Static_assert(CONFIG_ESP_MAIN_TASK_STACK_SIZE >= 16 * 1024,
                   "V2 full UI must have at least a 16 KiB main task stack");
    /* LVGL TLSF has a compile-time pool size ceiling independent of ESP heap. */
    enum { V2_UI_POOL_BYTES = 192 * 1024 };
    _Static_assert(LV_MEM_SIZE + LV_MEM_POOL_EXPAND_SIZE >= V2_UI_POOL_BYTES,
                   "V2 sdkconfig must allow the additional LVGL PSRAM pool");
    const size_t ui_pool_bytes = V2_UI_POOL_BYTES;
    void *ui_pool = heap_caps_malloc(ui_pool_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ui_pool) {
        ESP_LOGE(TAG, "ESP heap cannot allocate V2 LVGL PSRAM pool (%u bytes)", (unsigned)ui_pool_bytes);
        return;
    }
    if (!lv_mem_add_pool(ui_pool, ui_pool_bytes)) {
        heap_caps_free(ui_pool);
        ESP_LOGE(TAG, "LVGL TLSF rejected V2 PSRAM pool (%u bytes)", (unsigned)ui_pool_bytes);
        return;
    }
    ESP_LOGI(TAG, "V2 LVGL PSRAM pool: %u bytes", (unsigned)ui_pool_bytes);
#endif
    uint32_t buffer_size = BOARD_LCD_WIDTH * 16 * 2;
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    buffer_size = MEDVE_V2_DMA_BYTES;
#endif
    uint8_t *drawbuf = heap_caps_malloc(buffer_size,
                                        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    if (!drawbuf) {
        buffer_size = BOARD_LCD_WIDTH * 16 * 2;
        drawbuf = heap_caps_malloc(buffer_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    }
    ESP_LOGI(TAG,"V2 DMA strip rows=%u",(unsigned)(buffer_size/(BOARD_LCD_WIDTH*2)));
#endif
    if (!drawbuf) {
        ESP_LOGE(TAG, "Cannot allocate LVGL DMA draw buffer");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    lv_display_t *display = lv_display_create(BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, drawbuf, NULL, buffer_size,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, display_flush);
#if CONFIG_MEDVE_NATIVE_AMOLED
    lv_display_add_event_cb(display, amoled_v1_rounder, LV_EVENT_INVALIDATE_AREA, NULL);
#endif

    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, display);
    lv_indev_set_read_cb(input, touch_read);
    create_pages();
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_mem_monitor_t ui_memory;
    lv_mem_monitor(&ui_memory);
    ESP_LOGI(TAG, "V2 LVGL after HOME: free=%u largest=%u bytes",
             (unsigned)ui_memory.free_size, (unsigned)ui_memory.free_biggest_size);
#endif

    ESP_LOGI(TAG, "LVGL 9 HOME ready; Russian glyphs and touch scrolling");
    TickType_t last = xTaskGetTickCount();
    uint32_t next_log = 0;
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    bool v2_first_flush_reported = false;
#endif
    for (;;) {
        TickType_t now = xTaskGetTickCount();
        uint32_t passed = (now - last) * portTICK_PERIOD_MS;
        last = now;
        lv_tick_inc(passed);
        /* Publish the second boundary BEFORE LVGL reads newer touches:
           owner events must never be processed before an older SNN tick. */
        const int64_t time_ms=esp_timer_get_time()/1000;
        battery_poll(time_ms);
        mic_lab_poll(time_ms);
        medve_snn_lab_ui_tick(time_ms);
        uint32_t sleep_ms = lv_timer_handler();
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        if (!v2_first_flush_reported && flushes != 0) {
            v2_first_flush_reported = true;
            ESP_LOGI(TAG, "V2 first render: flushes=%lu main stack min free=%u/%u bytes",
                     (unsigned long)flushes, (unsigned)uxTaskGetStackHighWaterMark(NULL),
                     (unsigned)CONFIG_ESP_MAIN_TASK_STACK_SIZE);
        }
#endif
        perf_log();
#if CONFIG_MEDVE_NATIVE_SNN_LAB
        lab_poll();
#else
        diag_poll();
#endif
        if (flushes >= next_log + 200) {
            ESP_LOGI(TAG, "flushes=%lu pixels=%lu touch_ok=%lu touch_err=%lu",
                     (unsigned long)flushes, (unsigned long)flush_pixels,
                     (unsigned long)touch_reads_ok,
                     (unsigned long)touch_reads_failed);
            medve_bench_heap_log(TAG,"UI");
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
            ESP_LOGI(TAG, "V2 main stack min free=%u/%u bytes",
                     (unsigned)uxTaskGetStackHighWaterMark(NULL),
                     (unsigned)CONFIG_ESP_MAIN_TASK_STACK_SIZE);
#endif
            next_log = flushes;
        }
        if (sleep_ms < 5) sleep_ms = 5;
        if (sleep_ms > 25) sleep_ms = 25;
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        const TickType_t pause = pdMS_TO_TICKS(sleep_ms);
        vTaskDelay(pause ? pause : 1);
#else
        vTaskDelay(pdMS_TO_TICKS(sleep_ms));
#endif
    }
}
