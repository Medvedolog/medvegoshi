/* V1 bench: explicit, volatile WPA2 station. Never starts an AP or calls a
 * cloud endpoint. Radio initialization and connection run off the UI task. */
#include "amoled_v1_wifi.h"
#include "amoled_v1_wifi_policy.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>

enum wifi_view {
    WIFI_OFF, WIFI_STARTING, WIFI_CONNECTING, WIFI_CONNECTED, WIFI_STOPPING,
    WIFI_FAILED, WIFI_TIMEOUT, WIFI_SERVICE_ERROR, WIFI_CLEANUP_ERROR
};
enum { CONNECT_SECONDS = 25 };

static atomic_int view = WIFI_OFF;
static TaskHandle_t owner;
static esp_netif_t *netif;
static bool driver_live; /* Wi-Fi owner only; true until confirmed deinitialized. */
static wifi_config_t pending; /* LVGL writes before notify; owner consumes it. */
static lv_obj_t *screen, *return_screen, *status_label, *network_field;
static lv_obj_t *password_field, *keyboard, *connect_button, *stop_button;
static lv_timer_t *poll_timer;
static const char *form_error;
extern const lv_font_t medve_ru_font;

static void events(void *arg, esp_event_base_t base, int32_t event, void *data)
{
    TaskHandle_t task = arg;
    if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ip = data;
        if (ip && ip->esp_netif == netif && ip->ip_info.ip.addr)
            xTaskNotify(task, EVT_IP, eSetBits);
    } else if (base == WIFI_EVENT && event == WIFI_EVENT_STA_DISCONNECTED) {
        xTaskNotify(task, EVT_DOWN, eSetBits);
    } else if (base == WIFI_EVENT && event == WIFI_EVENT_STA_STOP) {
        xTaskNotify(task, EVT_STOP, eSetBits);
    }
}

static esp_err_t prepare_network(void)
{
    if (netif) return ESP_OK;
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    esp_netif_config_t ncfg = ESP_NETIF_DEFAULT_WIFI_STA();
    esp_netif_t *n = esp_netif_new(&ncfg);
    if (!n) return ESP_ERR_NO_MEM;
    err = esp_netif_attach_wifi_station(n);
    if (err == ESP_OK) err = esp_wifi_set_default_wifi_sta_handlers();
    if (err != ESP_OK) {
        esp_netif_destroy_default_wifi(n);
        return err;
    }
    netif = n;
    return ESP_OK;
}

static bool retire_driver(void)
{
    if (!driver_live) return true;
    const esp_err_t err = esp_wifi_deinit();
    if (err != ESP_OK && err != ESP_ERR_WIFI_NOT_INIT) return false;
    driver_live = false;
    return true;
}

static enum wifi_view connect_until_stopped(void)
{
    esp_err_t err = prepare_network();
    wifi_init_config_t icfg = WIFI_INIT_CONFIG_DEFAULT();
    icfg.nvs_enable = 0;
    bool start_attempted = false, ip_seen = false;
    esp_event_handler_instance_t wifi_events = NULL, ip_events = NULL;
    enum wifi_view result = WIFI_SERVICE_ERROR;
    if (err == ESP_OK) {
        err = esp_wifi_init(&icfg);
        driver_live = err == ESP_OK;
    }
    if (err == ESP_OK)
        err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                  events, owner, &wifi_events);
    if (err == ESP_OK)
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                  events, owner, &ip_events);
    if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_STA, &pending);
    medve_v1_wifi_wipe(&pending, sizeof(pending));
    uint32_t bits = 0;
    bool cancelled = xTaskNotifyWait(0, UINT32_MAX, &bits, 0) == pdTRUE &&
                     (bits & CMD_STOP);
    if (!cancelled && err == ESP_OK) {
        start_attempted = true;
        err = esp_wifi_start();
        cancelled = xTaskNotifyWait(0, UINT32_MAX, &bits, 0) == pdTRUE &&
                    (bits & CMD_STOP);
    }
    if (cancelled) result = WIFI_OFF;
    else if (err == ESP_OK && esp_wifi_connect() == ESP_OK) {
        atomic_store(&view, WIFI_CONNECTING);
        TickType_t start = xTaskGetTickCount();
        const TickType_t limit = pdMS_TO_TICKS(CONNECT_SECONDS * 1000);
        for (;;) {
            TickType_t elapsed = xTaskGetTickCount() - start;
            if (!ip_seen && elapsed >= limit) {
                result = WIFI_TIMEOUT;
                break;
            }
            const TickType_t remaining = ip_seen ? portMAX_DELAY : limit - elapsed;
            if (xTaskNotifyWait(0, UINT32_MAX, &bits, remaining) != pdTRUE)
                continue;
            const enum medve_v1_wifi_next next = medve_v1_wifi_next(bits);
            if (next == WIFI_CANCELLED) { result = WIFI_OFF; break; }
            if (next == WIFI_LINK_LOST) { result = WIFI_FAILED; break; }
            if (next == WIFI_CHECK_IP) {
                wifi_ap_record_t ap;
                esp_netif_ip_info_t info;
                if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
                    esp_netif_get_ip_info(netif, &info) == ESP_OK && info.ip.addr) {
                    ip_seen = true;
                    atomic_store(&view, WIFI_CONNECTED);
                }
            }
        }
    }

    atomic_store(&view, WIFI_STOPPING);
    if (start_attempted && esp_wifi_stop() == ESP_OK) {
        /* Do not accept another attempt until the old STOP normally drains. */
        const TickType_t stop_start = xTaskGetTickCount();
        const TickType_t stop_limit = pdMS_TO_TICKS(1000);
        while ((TickType_t)(xTaskGetTickCount() - stop_start) < stop_limit) {
            if (xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(50)) == pdTRUE &&
                (bits & EVT_STOP)) break;
        }
    }
    if (ip_events)
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_events);
    if (wifi_events)
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_events);
    if (!retire_driver()) result = WIFI_CLEANUP_ERROR;
    /* Stale wake bits cannot belong to a newer session: UI is still STOPPING. */
    xTaskNotifyWait(0, UINT32_MAX, &bits, 0);
    return result;
}

static void wifi_owner(void *unused)
{
    (void)unused;
    for (;;) {
        uint32_t bits;
        if (xTaskNotifyWait(0, UINT32_MAX, &bits, portMAX_DELAY) != pdTRUE)
            continue;
        if (atomic_load(&view) == WIFI_CLEANUP_ERROR) {
            if (bits & CMD_STOP) {
                atomic_store(&view, WIFI_STOPPING);
                esp_wifi_stop();
                atomic_store(&view, retire_driver() ? WIFI_OFF : WIFI_CLEANUP_ERROR);
            }
        } else if (bits & CMD_START) {
            if (bits & CMD_STOP) {
                medve_v1_wifi_wipe(&pending, sizeof(pending));
                atomic_store(&view, WIFI_OFF);
            } else {
                atomic_store(&view, connect_until_stopped());
            }
        }
    }
}

static bool editable(enum wifi_view s)
{
    return s == WIFI_OFF || s == WIFI_FAILED || s == WIFI_TIMEOUT ||
           s == WIFI_SERVICE_ERROR;
}

static void render(lv_timer_t *timer)
{
    (void)timer;
    static const char *const labels[] = {
        [WIFI_OFF] = "Wi-Fi выключен",
        [WIFI_STARTING] = "Включаем Wi-Fi…",
        [WIFI_CONNECTING] = "Подключаемся…",
        [WIFI_CONNECTED] = "Подключено к сети",
        [WIFI_STOPPING] = "Выключаем Wi-Fi…",
        [WIFI_FAILED] = "Связь не установлена или потеряна",
        [WIFI_TIMEOUT] = "Нет ответа от сети",
        [WIFI_SERVICE_ERROR] = "Не удалось запустить Wi-Fi",
        [WIFI_CLEANUP_ERROR] = "Wi-Fi не выключился. Повторите.",
    };
    const enum wifi_view s = atomic_load(&view);
    const char *message = form_error ? form_error : labels[s];
    if (strcmp(lv_label_get_text(status_label), message)) lv_label_set_text(status_label, message);
    if (editable(s)) lv_obj_remove_state(connect_button, LV_STATE_DISABLED);
    else lv_obj_add_state(connect_button, LV_STATE_DISABLED);
    if (editable(s) || s == WIFI_STOPPING) lv_obj_add_state(stop_button, LV_STATE_DISABLED);
    else lv_obj_remove_state(stop_button, LV_STATE_DISABLED);
}

static void dismiss_keyboard(void)
{
    lv_keyboard_set_textarea(keyboard, NULL);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

/* Stock LVGL lacks four printable ASCII keys. Keep its lower/upper
 * layout, and complete the symbols page so passwords are not restricted. */
static const char *const symbols[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "abc", "+", "&", "/", "*", "=", "%", "!", "?", "#", "<", ">", "\n",
    "\\", "@", "$", "(", ")", "{", "}", "[", "]", ";", "\"", "'", "\n",
    "^", "|", "~", "`", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""
};
static const lv_buttonmatrix_ctrl_t symbol_ctrl[] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2,
    LV_BUTTONMATRIX_CTRL_NO_REPEAT | 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 4, 1, LV_BUTTONMATRIX_CTRL_NO_REPEAT | 2
};

static void keyboard_done(lv_event_t *event)
{
    (void)event;
    dismiss_keyboard();
}

static void input_clicked(lv_event_t *event)
{
    lv_keyboard_set_textarea(keyboard, lv_event_get_current_target(event));
    lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void connect_clicked(lv_event_t *event)
{
    (void)event;
    if (!editable(atomic_load(&view))) return;
    const char *ssid = lv_textarea_get_text(network_field);
    const char *key = lv_textarea_get_text(password_field);
    if (!medve_v1_wifi_input_valid(ssid, key)) {
        form_error = "Имя: до 32 байт. Пароль: 8–63 символа.";
        render(NULL);
        return;
    }
    if (!owner && xTaskCreate(wifi_owner, "v1_wifi", 5120, NULL, 4, &owner) != pdPASS) {
        form_error = "Не хватило памяти для Wi-Fi";
        render(NULL);
        return;
    }
    memset(&pending, 0, sizeof(pending));
    memcpy(pending.sta.ssid, ssid, strlen(ssid));
    memcpy(pending.sta.password, key, strlen(key));
    pending.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    pending.sta.pmf_cfg.capable = true;
    dismiss_keyboard();
    lv_textarea_set_text(password_field, "");
    form_error = NULL;
    atomic_store(&view, WIFI_STARTING);
    xTaskNotify(owner, CMD_START, eSetBits);
    render(NULL);
}

static void stop_clicked(lv_event_t *event)
{
    (void)event;
    form_error = NULL;
    if (owner && !editable(atomic_load(&view))) xTaskNotify(owner, CMD_STOP, eSetBits);
}

static void go_back(lv_event_t *event)
{
    (void)event;
    lv_timer_pause(poll_timer);
    dismiss_keyboard();
    lv_textarea_set_text(password_field, "");
    lv_textarea_set_text(network_field, "");
    form_error = NULL;
    lv_screen_load(return_screen);
}

static lv_obj_t *button(lv_obj_t *parent, const char *title, int x, int y,
                        int width, lv_event_cb_t clicked)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, width, 43);
    lv_obj_align(b, LV_ALIGN_TOP_MID, x, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x0f766e), 0);
    lv_obj_t *label = lv_label_create(b);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, &medve_ru_font, 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(b, clicked, LV_EVENT_CLICKED, NULL);
    return b;
}

static lv_obj_t *field(const char *hint, int y, bool secret)
{
    lv_obj_t *ta = lv_textarea_create(screen);
    lv_textarea_set_one_line(ta, true);
    lv_obj_set_size(ta, 320, 44);
    lv_obj_align(ta, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_text_font(ta, &medve_ru_font, 0);
    lv_textarea_set_placeholder_text(ta, hint);
    lv_textarea_set_max_length(ta, secret ? 63 : 32);
    if (secret) {
        lv_textarea_set_password_mode(ta, true);
        lv_textarea_set_password_show_time(ta, 0);
    }
    lv_obj_add_event_cb(ta, input_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ta, keyboard_done, LV_EVENT_READY, NULL);
    return ta;
}

void medve_v1_wifi_open(lv_obj_t *home)
{
    return_screen = home;
    if (!screen) {
        screen = lv_obj_create(NULL);
        lv_obj_set_style_bg_color(screen, lv_color_hex(0x111827), 0);
        lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *heading = lv_label_create(screen);
        lv_obj_set_style_text_font(heading, &medve_ru_font, 0);
        lv_obj_set_style_text_color(heading, lv_color_hex(0xf8fafc), 0);
        lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 15);
        lv_label_set_text(heading, "Wi-Fi · 2,4 ГГц");
        status_label = lv_label_create(screen);
        lv_obj_set_width(status_label, 320);
        lv_obj_set_style_text_font(status_label, &medve_ru_font, 0);
        lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(status_label, lv_color_hex(0xf8fafc), 0);
        lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 43);
        network_field = field("Имя сети (SSID)", 82, false);
        password_field = field("Пароль WPA2", 135, true);
        connect_button = button(screen, "Подключить", -82, 195, 152, connect_clicked);
        stop_button = button(screen, "Выключить", 82, 195, 152, stop_clicked);
        button(screen, "Назад", 0, 253, 152, go_back);
        keyboard = lv_keyboard_create(screen);
        lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_SPECIAL, symbols, symbol_ctrl);
        lv_obj_set_size(keyboard, lv_pct(100), 182);
        lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_event_cb(keyboard, keyboard_done, LV_EVENT_READY, NULL);
        lv_obj_add_event_cb(keyboard, keyboard_done, LV_EVENT_CANCEL, NULL);
        dismiss_keyboard();
        poll_timer = lv_timer_create(render, 250, NULL);
    }
    render(NULL);
    lv_timer_resume(poll_timer);
    lv_screen_load(screen);
}
