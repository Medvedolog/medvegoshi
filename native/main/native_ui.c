/*
 * MedveGoshi Native N1c - native LVGL 9 HOME and ES3C28P touch bridge.
 *
 * One UI/flush owner; no Python, no parallel SPI transactions, no VFS writes.
 * Unported app entries are disabled intentionally instead of pretending
 * that Zoo/Pip/CatWalk have already been ported.
 */
#include "native_ui.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "src/draw/sw/lv_draw_sw_utils.h"

#include "board_es3c28p.h"
#include "pip_screen.h"
#include "zoo_ui.h"
#include "ryska_screen.h"
#include "native_storage.h"
#include "snn_lab.h"
#include "snn_expression.h"
#include "esp_timer.h"
#include "sdkconfig.h"

extern const lv_font_t medve_ru_font;
static const char *TAG = "medve_lvgl";
static spi_device_handle_t lcd;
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
static lv_obj_t *label_diag;
#if CONFIG_MEDVE_NATIVE_SNN_LAB
static lv_obj_t *lab_label;
static lv_obj_t *lab_button;
#endif
static uint32_t flushes;
static uint32_t flush_pixels;
static uint32_t touch_reads_failed;
static uint32_t touch_reads_ok;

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

static void display_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixel_map)
{
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;
    const uint32_t pixels = (uint32_t)(w * h);
    const uint8_t column[] = {
        (uint8_t)(area->x1 >> 8), (uint8_t)area->x1,
        (uint8_t)(area->x2 >> 8), (uint8_t)area->x2
    };
    const uint8_t row[] = {
        (uint8_t)(area->y1 >> 8), (uint8_t)area->y1,
        (uint8_t)(area->y2 >> 8), (uint8_t)area->y2
    };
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
    esp_err_t err = i2c_master_transmit_receive(ts, &reg, 1, raw,
                                                 sizeof(raw), 60);
    if (err != ESP_OK) {
        ++touch_reads_failed;
        goto report;
    }
    ++touch_reads_ok;
    uint8_t count = raw[0] & 15;
    uint8_t event = raw[1] >> 6;
    if (count != 1 || (event != 0 && event != 2)) goto report;
    x = ((raw[1] & 15) << 8) | raw[2];
    y = ((raw[3] & 15) << 8) | raw[4];
    /* Board reference TOUCH_MIRROR_X true; verify on real hardware. */
    x = BOARD_LCD_WIDTH - 1 - x;
    if (x < 0 || x >= BOARD_LCD_WIDTH || y < 0 || y >= BOARD_LCD_HEIGHT)
        goto report;
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = x;
    data->point.y = y;
report:
    /* Same LVGL task reads FT6336 and records contacts; no concurrent
       I2C bus reads. The neural worker gets a COPY through its queue. */
    medve_snn_lab_touch(data->state == LV_INDEV_STATE_PRESSED,
                        x, y, esp_timer_get_time() / 1000);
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

static void diag_cb(lv_event_t *event)
{
    (void)event;
    lv_screen_load(screen_diag);
}

#if CONFIG_MEDVE_NATIVE_SNN_LAB
static void lab_toggle_cb(lv_event_t *event)
{
    (void)event;
    if (medve_snn_lab_active()) {
        medve_snn_lab_pause();
        lv_label_set_text(lab_label,"Пауза. Весы в PSRAM.\nЗаписи Flash нет.");
        lv_label_set_text(lv_obj_get_child(lab_button,0),"Продолжить тест");
    } else {
        const bool ok=medve_snn_lab_start();
        lv_label_set_text(lab_label,ok
            ? "Теневой мозг работает.\nТолько FT6336; часы — uptime.\nНет RTC/IMU/микрофона.\nАккумулятор условный.\nЗвук и сохранение ВЫКЛ."
            : "Отказ: PSRAM или очередь.\nСохранения не изменены.");
        if(ok)lv_label_set_text(lv_obj_get_child(lab_button,0),"Пауза теста");
    }
}
static void lab_poll(void)
{
    medve_snn_lab_result_t result;
    /* All LVGL changes happen ONLY here, never in the worker. */
    if(lv_screen_active()!=screen_diag)return;
    while(medve_snn_lab_take(&result)){
        char label[256];
        medve_snn_expression_t expr;
        const bool mapped=medve_snn_expression_get(result.action,&expr);
        snprintf(label,sizeof(label),
                 "Секунда %lu | %lu мкс\nДействие %u: %s\n"
                 "Движение: %s\nРеплика: %s\n"
                 "Звук: %s (отключён)",
                 (unsigned long)(result.timestamp_ms/1000),
                 (unsigned long)result.elapsed_us,
                 (unsigned)result.action,
                 mapped?expr.name:"неизвестно",
                 mapped&&expr.movement?expr.movement:"нет",
                 mapped&&expr.speech?expr.speech:"нет",
                 mapped&&expr.sound?expr.sound:"нет");
        lv_label_set_text(lab_label,result.ok?label:
                          "ОШИБКА нейросети.\nРабота остановлена.");
    }
    if(medve_snn_lab_failed()){
        lv_label_set_text(lv_obj_get_child(lab_button,0),"Ошибка / стоп");
        lv_obj_add_state(lab_button,LV_STATE_DISABLED);
    }
}
#endif

#if CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING
static void storage_confirm_cb(lv_event_t *event)
{
    (void)event;
    if (!storage_armed) {
        storage_armed = true;
        lv_label_set_text(storage_label,
            "ВНИМАНИЕ: только новая Flash!\n"
            "Проверьте пустой раздел.\n"
            "Повторите нажатие.");
        lv_obj_add_flag(storage_confirm_button, LV_OBJ_FLAG_CLICKABLE);
        return;
    }
    storage_armed = false;
    const bool created = medve_storage_provision_blank(true);
    lv_label_set_text(storage_label, created
        ? "LittleFS подготовлена.\nДанные не затронуты."
        : "Отказ: раздел не пуст\nили схема не совпала.\nНичего не стирали.");
    lv_obj_add_state(storage_confirm_button, LV_STATE_DISABLED);
}

static void storage_cb(lv_event_t *event)
{
    (void)event;
    storage_armed = false;
    lv_label_set_text(storage_label,
        medve_storage_is_mounted()
        ? "LittleFS уже смонтирована.\nПовторная инициализация запрещена."
        : "Создать хранилище?\nТолько для новой чистой Flash.\nДва нажатия для подтверждения.");
    if (!medve_storage_is_mounted())
        lv_obj_remove_state(storage_confirm_button, LV_STATE_DISABLED);
    else lv_obj_add_state(storage_confirm_button, LV_STATE_DISABLED);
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
    lv_obj_set_height(button, 37);
    lv_obj_set_style_radius(button, 7, 0);
    lv_obj_set_style_bg_color(button,
        available ? lv_color_hex(0x0f766e) : lv_color_hex(0x374151), 0);
    make_label(button, text, 190);
    lv_obj_center(lv_obj_get_child(button, 0));
    if (available) {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_add_state(button, LV_STATE_DISABLED);
    }
}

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
    lv_obj_set_size(list, 224, 251);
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
    lv_obj_t *foot = make_label(screen_home, "Native Zoo N2P", 220);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -2);

    screen_diag = make_page();
    lv_obj_t *title = make_label(screen_diag, "Диагностика", 220);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 4);
    label_diag = make_label(screen_diag, "ES8311: тест\nЗвук выключен\nLCD и тач: тест", 220);
#if CONFIG_MEDVE_NATIVE_SNN_LAB
    lv_obj_align(label_diag, LV_ALIGN_TOP_MID, 0, 27);
    lab_label=make_label(screen_diag,
        "Нейро LAB: выключен.\nОригинальный мозг seed=1.\n"
        "Режим без записи и звука.\nТолько тест, часы условные.", 224);
    lv_obj_align(lab_label, LV_ALIGN_TOP_MID, 0, 95);
    lab_button=lv_button_create(screen_diag);
    lv_obj_set_size(lab_button,205,36);
    lv_obj_align(lab_button,LV_ALIGN_BOTTOM_MID,0,-59);
    lv_obj_set_style_bg_color(lab_button,lv_color_hex(0x9a3412),0);
    lv_obj_t *lab_caption=make_label(lab_button,"Включить тест мозга",198);
    lv_obj_center(lab_caption);
    lv_obj_add_event_cb(lab_button,lab_toggle_cb,LV_EVENT_CLICKED,NULL);
#else
    lv_obj_align(label_diag, LV_ALIGN_CENTER, 0, -10);
#endif
    lv_obj_t *back = lv_button_create(screen_diag);
    lv_obj_set_size(back, 200, 43);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x0f766e), 0);
    lv_obj_t *back_label = make_label(back, "Назад", 170);
    lv_obj_center(back_label);
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
    /* Pip is the welcoming character; HOME is one tap away.
       Fall back to the menu if the face canvas could not allocate. */
    if (pip_ready) medve_pip_screen_open();
    else lv_screen_load(screen_home);
}

void medve_native_ui_run(spi_device_handle_t spi,
                         i2c_master_dev_handle_t touch)
{
    lcd = spi;
    ts = touch;
    lv_init();
    const uint32_t buffer_size = BOARD_LCD_WIDTH * 16 * 2;
    uint8_t *drawbuf = heap_caps_malloc(buffer_size,
                                        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!drawbuf) {
        ESP_LOGE(TAG, "Cannot allocate LVGL DMA draw buffer");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    lv_display_t *display = lv_display_create(BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, drawbuf, NULL, buffer_size,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, display_flush);

    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, display);
    lv_indev_set_read_cb(input, touch_read);
    create_pages();

    ESP_LOGI(TAG, "LVGL 9 HOME ready; Russian glyphs and touch scrolling");
    TickType_t last = xTaskGetTickCount();
    uint32_t next_log = 0;
    for (;;) {
        TickType_t now = xTaskGetTickCount();
        uint32_t passed = (now - last) * portTICK_PERIOD_MS;
        last = now;
        lv_tick_inc(passed);
        /* Publish the second boundary BEFORE LVGL reads newer touches:
           owner events must never be processed before an older SNN tick. */
        medve_snn_lab_ui_tick(esp_timer_get_time()/1000);
        uint32_t sleep_ms = lv_timer_handler();
#if CONFIG_MEDVE_NATIVE_SNN_LAB
        lab_poll();
#endif
        if (flushes >= next_log + 200) {
            ESP_LOGI(TAG, "flushes=%lu pixels=%lu touch_ok=%lu touch_err=%lu",
                     (unsigned long)flushes, (unsigned long)flush_pixels,
                     (unsigned long)touch_reads_ok,
                     (unsigned long)touch_reads_failed);
            next_log = flushes;
        }
        if (sleep_ms < 5) sleep_ms = 5;
        if (sleep_ms > 25) sleep_ms = 25;
        vTaskDelay(pdMS_TO_TICKS(sleep_ms));
    }
}
