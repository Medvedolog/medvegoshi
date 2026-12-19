/*
 * MedveGoshi Native N1c - ES3C28P LCD, touch and LVGL HOME.
 *
 * No MicroPython, external graphics, Wi-Fi, NVS writes or codec writes.
 * This intentionally DOES NOT play audio: the ES8311 clock, I2S and
 * DAC/PA sequence must first be verified against a known-good reference.
 *
 * Expected: native LVGL Russian scrollable HOME and diagnostic page,
 * FT6336 input, and read-only ES8311 IDs (audio test opt-in).
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "bench_heap.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_AMOLED
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
#include "board_amoled_v2.h"
#else
#include "board_amoled_v1.h"
#endif
#include "audio_es8311.h"
#include "native_ui.h"
#include "native_storage.h"

void app_main(void)
{
    const char *tag="medve_amoled";
    ESP_LOGW(tag,"AMOLED experimental, no auto-format");
    i2c_master_dev_handle_t touch=NULL;
    i2c_master_bus_handle_t audio_bus=NULL;
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    esp_err_t err=medve_v2_init(&touch,&audio_bus);
#else
    esp_err_t err=medve_v1_init(&touch,&audio_bus);
#endif
    if (err!=ESP_OK) {
        ESP_LOGE(tag,"Board stopped before entering UI: %s",esp_err_to_name(err));
        return;
    }
#if !CONFIG_MEDVE_NATIVE_AMOLED_V2
    if (!medve_storage_mount_fresh())
        ESP_LOGW(tag,"LittleFS not mounted; no formatting attempted");
#endif
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    if (!medve_audio_pip_start(audio_bus))
        ESP_LOGW(tag,"Audio task unavailable; UI remains usable");
#endif
    medve_bench_heap_log(tag,"boot");
    medve_native_ui_run(NULL,touch);
}
#else
#include "board_es3c28p.h"
#include "audio_es8311.h"
#include "native_ui.h"
#include "native_storage.h"
#include "pip_probe.h"
#include "sdkconfig.h"

static const char *TAG = "medve_native";
enum { BAND_ROWS = 40, TOUCH_POLL_MS = 100, I2C_TIMEOUT_MS = 100 };

static esp_err_t lcd_send_command(spi_device_handle_t spi, uint8_t cmd)
{
    gpio_set_level(BOARD_LCD_DC, 0);
    spi_transaction_t t = {0};
    t.flags = SPI_TRANS_USE_TXDATA;
    t.length = 8;
    t.tx_data[0] = cmd;
    return spi_device_polling_transmit(spi, &t);
}

static esp_err_t lcd_send_param(spi_device_handle_t spi, const uint8_t *value, size_t count)
{
    if (count > 4) {
        return ESP_ERR_INVALID_SIZE;
    }
    gpio_set_level(BOARD_LCD_DC, 1);
    spi_transaction_t t = {0};
    t.flags = SPI_TRANS_USE_TXDATA;
    t.length = count * 8;
    if (count) {
        memcpy(t.tx_data, value, count);
    }
    return spi_device_polling_transmit(spi, &t);
}

static void lcd_command(spi_device_handle_t spi, uint8_t cmd,
                        const uint8_t *data, size_t data_len)
{
    ESP_ERROR_CHECK(lcd_send_command(spi, cmd));
    if (data_len > 0) {
        ESP_ERROR_CHECK(lcd_send_param(spi, data, data_len));
    }
}

static spi_device_handle_t lcd_init(void)
{
    const gpio_config_t lines = {
        .pin_bit_mask = (1ULL << BOARD_LCD_DC) | (1ULL << BOARD_LCD_BACKLIGHT),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&lines));
    ESP_ERROR_CHECK(gpio_set_level(BOARD_LCD_BACKLIGHT, 0));

    const spi_bus_config_t bus = {
        .mosi_io_num = BOARD_LCD_MOSI,
        .miso_io_num = BOARD_LCD_MISO,
        .sclk_io_num = BOARD_LCD_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOARD_LCD_WIDTH * BAND_ROWS * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(BOARD_LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO));

    const spi_device_interface_config_t dev = {
        .clock_speed_hz = BOARD_LCD_SPI_HZ,
        .mode = 0,
        .spics_io_num = BOARD_LCD_CS,
        .queue_size = 1,
    };
    spi_device_handle_t spi = NULL;
    ESP_ERROR_CHECK(spi_bus_add_device(BOARD_LCD_SPI_HOST, &dev, &spi));

    /* Exact bring-up command ordering previously observed for ES3C28P. */
    lcd_command(spi, 0x01, NULL, 0); /* SWRESET */
    vTaskDelay(pdMS_TO_TICKS(150));
    lcd_command(spi, 0x11, NULL, 0); /* SLPOUT */
    vTaskDelay(pdMS_TO_TICKS(120));
    const uint8_t rgb565[] = {0x55};
    const uint8_t madctl[] = {0x48}; /* Portrait MX + BGR */
    lcd_command(spi, 0x3A, rgb565, sizeof(rgb565));
    lcd_command(spi, 0x36, madctl, sizeof(madctl));
    lcd_command(spi, 0x21, NULL, 0); /* IPS INVON */
    lcd_command(spi, 0x13, NULL, 0); /* NORON */
    lcd_command(spi, 0x29, NULL, 0); /* DISPON */
    vTaskDelay(pdMS_TO_TICKS(30));

    ESP_LOGI(TAG, "ILI9341 configured at %d Hz (%dx%d)",
             BOARD_LCD_SPI_HZ, BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT);
    return spi;
}

static void lcd_draw_diagnostic(spi_device_handle_t spi)
{
    /* RGB565 pixels are stored in on-wire order; SPI transfers MSB first. */
    static const uint16_t colors[8] = {
        0xFFFF, 0xF800, 0x07E0, 0x001F,
        0x07FF, 0xF81F, 0xFFE0, 0x0000
    };
    const size_t len = BOARD_LCD_WIDTH * BAND_ROWS * 2;
    uint8_t *dma = heap_caps_malloc(len, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!dma) {
        ESP_LOGE(TAG, "No internal DMA memory for LCD test pattern");
        return;
    }

    const uint8_t column[] = {0, 0, 0, BOARD_LCD_WIDTH - 1};
    const uint8_t row[] = {0, 0, (BOARD_LCD_HEIGHT - 1) >> 8,
                           (BOARD_LCD_HEIGHT - 1) & 255};
    lcd_command(spi, 0x2A, column, sizeof(column)); /* CASET */
    lcd_command(spi, 0x2B, row, sizeof(row));       /* PASET */
    lcd_command(spi, 0x2C, NULL, 0);                /* RAMWR */

    for (size_t band = 0; band < sizeof(colors) / sizeof(colors[0]); ++band) {
        const uint8_t hi = colors[band] >> 8;
        const uint8_t lo = colors[band] & 255;
        for (size_t n = 0; n < len; n += 2) {
            dma[n] = hi;
            dma[n + 1] = lo;
        }
        gpio_set_level(BOARD_LCD_DC, 1);
        spi_transaction_t t = {0};
        t.tx_buffer = dma;
        t.length = len * 8;
        ESP_ERROR_CHECK(spi_device_polling_transmit(spi, &t));
    }
    heap_caps_free(dma);
    ESP_ERROR_CHECK(gpio_set_level(BOARD_LCD_BACKLIGHT, 1));
    ESP_LOGI(TAG, "LCD 8-band RGB565 diagnostic drawn; backlight on");
}

static i2c_master_bus_handle_t board_i2c_init(void)
{
    const i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = BOARD_I2C_SDA,
        .scl_io_num = BOARD_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus));
    return bus;
}

static bool i2c_add_if_present(i2c_master_bus_handle_t bus, uint8_t addr,
                               i2c_master_dev_handle_t *dev)
{
    esp_err_t probe = i2c_master_probe(bus, addr, I2C_TIMEOUT_MS);
    if (probe != ESP_OK) {
        ESP_LOGW(TAG, "No I2C response at 0x%02x: %s", addr, esp_err_to_name(probe));
        return false;
    }
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &config, dev));
    ESP_LOGI(TAG, "I2C device at 0x%02x present", addr);
    return true;
}

static esp_err_t read_register(i2c_master_dev_handle_t dev, uint8_t reg,
                               uint8_t *out, size_t count)
{
    return i2c_master_transmit_receive(dev, &reg, 1, out, count, I2C_TIMEOUT_MS);
}

static void codec_probe_read_only(i2c_master_bus_handle_t bus)
{
    i2c_master_dev_handle_t codec = NULL;
    if (!i2c_add_if_present(bus, BOARD_CODEC_ADDR, &codec)) {
        return;
    }
    uint8_t id_hi = 0, id_lo = 0;
    esp_err_t a = read_register(codec, 0xFD, &id_hi, 1);
    esp_err_t b = read_register(codec, 0xFE, &id_lo, 1);
    if (a == ESP_OK && b == ESP_OK && id_hi == 0x83 && id_lo == 0x11) {
        ESP_LOGI(TAG, "ES8311 identity FD=%02x FE=%02x: OK (read-only)", id_hi, id_lo);
    } else {
        ESP_LOGW(TAG, "ES8311 ID UNVERIFIED: FD=%02x (%s), FE=%02x (%s)",
                 id_hi, esp_err_to_name(a), id_lo, esp_err_to_name(b));
    }
    ESP_ERROR_CHECK(i2c_master_bus_rm_device(codec));
}

static i2c_master_dev_handle_t touch_init(i2c_master_bus_handle_t bus)
{
    ESP_ERROR_CHECK(gpio_set_direction(BOARD_TOUCH_RST, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(BOARD_TOUCH_RST, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(BOARD_TOUCH_RST, 1));
    vTaskDelay(pdMS_TO_TICKS(150));
    i2c_master_dev_handle_t touch = NULL;
    (void)i2c_add_if_present(bus, BOARD_TOUCH_ADDR, &touch);
    return touch;
}

static void __attribute__((unused)) touch_loop(i2c_master_dev_handle_t touch)
{
    bool last_down = false;
    int last_x = -100, last_y = -100;
    while (true) {
        uint8_t raw[5] = {0};
        esp_err_t err = read_register(touch, 0x02, raw, sizeof(raw));
        const int contact = (raw[0] & 0x0f);
        const int event = (raw[1] >> 6) & 3;
        const bool down = err == ESP_OK && contact == 1 && (event == 0 || event == 2);
        if (down) {
            const int x = ((raw[1] & 15) << 8) | raw[2];
            const int y = ((raw[3] & 15) << 8) | raw[4];
            /* Diagnostic prints RAW touch positions; mirror calibration is N1. */
            if (!last_down || abs(x - last_x) > 8 || abs(y - last_y) > 8) {
                ESP_LOGI(TAG, "FT6336 touch raw x=%d y=%d event=%d", x, y, event);
                last_x = x;
                last_y = y;
            }
        } else if (last_down) {
            ESP_LOGI(TAG, "FT6336 touch released");
        }
        last_down = down;
        vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "MedveGoshi Native N0 / ES3C28P / ESP-IDF; no Python runtime");
    ESP_LOGW(TAG, "EXPERIMENTAL: LAB BUILD: HARDWARE ACCEPTANCE PENDING, NO SAVE MIGRATION");
    medve_bench_heap_log(TAG,"boot");

    /* PA is active-LOW: hold disabled before any peripheral initialization.
       N0 does not enable DAC, start I2S or write ES8311 registers. */
    ESP_ERROR_CHECK(gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF));
    ESP_ERROR_CHECK(gpio_set_direction(BOARD_AUDIO_PA, GPIO_MODE_OUTPUT));

#if CONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK
    if (!medve_storage_boot_oneclick()) {
        ESP_LOGW(TAG, "Clean install: userdata unavailable, UI continues");
    }
#elif CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
    if (!medve_storage_mount_fresh()) {
        ESP_LOGW(TAG, "Fresh userdata unmounted; no auto-format, UI continues");
    }
#endif
    medve_pip_probe();
    spi_device_handle_t spi = lcd_init();
    lcd_draw_diagnostic(spi);

    i2c_master_bus_handle_t bus = board_i2c_init();
    codec_probe_read_only(bus);
#if CONFIG_MEDVE_NATIVE_AUDIO_SMOKE
    ESP_LOGW(TAG, "EXPERIMENTAL ES8311 speaker sine enabled by Kconfig");
    esp_err_t audio_err = medve_es8311_play_smoke(bus);
    ESP_LOGI(TAG, "Audio smoke result: %s", esp_err_to_name(audio_err));
#else
    ESP_LOGI(TAG, "ES8311 audio smoke disabled by default; PA stays off");
#endif
    i2c_master_dev_handle_t touch = touch_init(bus);
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO || CONFIG_MEDVE_NATIVE_MIC_LAB
    if (!medve_audio_pip_start(bus)) {
        ESP_LOGE(TAG, "Pip voice task failed; UI continues silently");
    }
#endif

    ESP_LOGI(TAG, "Starting LVGL HOME%s", touch ? "" : " without touch");
    medve_native_ui_run(spi, touch);
}

#endif /* CONFIG_MEDVE_NATIVE_AMOLED */
