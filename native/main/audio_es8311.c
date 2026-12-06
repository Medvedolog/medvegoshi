/*
 * ES3C28P N1 experimental codec bring-up.
 * Based on Espressif's CC0 ES8311/esp_codec_dev I2S example:
 * WeActStudio.ES8311MonoAudioCodecModule/Examples/i2s_es8311/main.
 *
 * IMPORTANT: compile-time opt-in only. Board PA is ACTIVE-LOW; the
 * default boot path never writes a codec register or enables the amp.
 */
#include "audio_es8311.h"

#include <math.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "voice.h"
#include "sdkconfig.h"
#include <stdint.h>
#include <string.h>

#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

#include "board_es3c28p.h"

static const char *TAG = "medve_audio";
enum { FRAMES_PER_BLOCK = 256, SMOKE_MS = 800 };
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static QueueHandle_t pip_queue;
static i2c_master_bus_handle_t pip_bus;
#endif

static esp_err_t play_signal(i2c_master_bus_handle_t bus, int pip_sound);

esp_err_t medve_es8311_play_smoke(i2c_master_bus_handle_t bus)
{
    return play_signal(bus, -1);
}

static esp_err_t play_signal(i2c_master_bus_handle_t bus, int pip_sound)
{
    if (bus == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Stereo 16-bit Philips protocol; physical ES8311 output is mono.
       Use 256x MCLK, which is 4.096 MHz at 16000 samples/sec. */
    i2s_chan_config_t chan_cfg =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;

    i2s_chan_handle_t tx = NULL;
    esp_err_t err = i2s_new_channel(&chan_cfg, &tx, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Cannot allocate I2S TX: %s", esp_err_to_name(err));
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BOARD_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = BOARD_I2S_MCLK,
            .bclk = BOARD_I2S_BCLK,
            .ws = BOARD_I2S_WS,
            .dout = BOARD_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Cannot configure I2S TX: %s", esp_err_to_name(err));
        i2s_del_channel(tx);
        return err;
    }
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Cannot enable I2S TX: %s", esp_err_to_name(err));
        i2s_del_channel(tx);
        return err;
    }

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = I2C_NUM_0,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = bus,
    };
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg);
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = I2S_NUM_0,
        .tx_handle = tx,
    };
    const audio_codec_data_if_t *data = audio_codec_new_i2s_data(&i2s_cfg);
    const audio_codec_gpio_if_t *gpio = audio_codec_new_gpio();
    if (!ctrl || !data || !gpio) {
        ESP_LOGE(TAG, "Cannot create ES8311 codec interfaces");
        /* Those resources are library-owned and cleaned with the device;
           failure before device construction keeps the PA off. */
        i2s_channel_disable(tx);
        i2s_del_channel(tx);
        return ESP_ERR_NO_MEM;
    }

    es8311_codec_cfg_t codec_cfg = {
        .ctrl_if = ctrl,
        .gpio_if = gpio,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = BOARD_AUDIO_PA,
        .pa_reverted = true,  /* FM8002E pin GPIO1 active LOW */
        .master_mode = false,
        .use_mclk = true,
        .mclk_div = 256,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    const audio_codec_if_t *codec = es8311_codec_new(&codec_cfg);
    if (!codec) {
        ESP_LOGE(TAG, "Failed to create ES8311 codec");
        i2s_channel_disable(tx);
        i2s_del_channel(tx);
        return ESP_FAIL;
    }

    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = codec,
        .data_if = data,
    };
    esp_codec_dev_handle_t dev = esp_codec_dev_new(&dev_cfg);
    if (!dev) {
        ESP_LOGE(TAG, "Failed to create codec device");
        i2s_channel_disable(tx);
        i2s_del_channel(tx);
        return ESP_FAIL;
    }

    esp_codec_dev_sample_info_t sample = {
        .sample_rate = BOARD_AUDIO_SAMPLE_RATE,
        .channel = 2,
        .channel_mask = 0x03,
        .bits_per_sample = 16,
    };
    if (esp_codec_dev_open(dev, &sample) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "Failed to open ES8311 (amp remains disabled)");
        err = ESP_FAIL;
        goto close_codec;
    }
    if (esp_codec_dev_set_out_vol(dev, 20.0f) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "Cannot set safe output volume");
        err = ESP_FAIL;
        goto close_codec;
    }

    /* A fixed phase-accumulator avoids expensive sinf() in every I2S block.
       256 samples per sine cycle with direct table lookup; error on small
       approximation does not create hard-edged square waves. */
    int16_t table[256];
    for (int i = 0; i < 256; ++i) {
        table[i] = (int16_t)(1600.0f *
            sinf(6.28318530718f * (float)i / 256.0f));
    }

    int16_t pcm[FRAMES_PER_BLOCK * 2];
    int16_t mono[FRAMES_PER_BLOCK];
    uint32_t phase = 0;
    const uint32_t step = (uint32_t)((880ULL << 24) /
                                    BOARD_AUDIO_SAMPLE_RATE);
    unsigned written_blocks = 0;
    int total = BOARD_AUDIO_SAMPLE_RATE * SMOKE_MS / 1000;
    if (pip_sound >= 0) {
        /* Only the audio task calls voice_say / voice_render.
           UI posts an integer event into the bounded queue. */
        voice_init(BOARD_AUDIO_SAMPLE_RATE);
        voice_set_volume(0.20f);
        voice_say(pip_sound);
        total = BOARD_AUDIO_SAMPLE_RATE * 3; /* hard maximum 3 seconds */
    }
    for (int offset = 0; offset < total; offset += FRAMES_PER_BLOCK) {
        if (pip_sound >= 0) {
            (void)voice_render(mono, FRAMES_PER_BLOCK);
        }
        for (int i = 0; i < FRAMES_PER_BLOCK; ++i) {
            int16_t v = 0;
            if (pip_sound >= 0) {
                v = mono[i];
                /* Skip trailing audio after the message finishes. */
            } else {
                uint32_t pos = phase >> 16;
                v = table[pos & 255];
                int at = offset + i;
                int remaining = total - at;
                if (at < 160) v = (int16_t)((int32_t)v * at / 160);
                if (remaining < 160) {
                    if (remaining <= 0) v = 0;
                    else v = (int16_t)((int32_t)v * remaining / 160);
                }
                phase += step;
            }
            pcm[2 * i] = v;
            pcm[2 * i + 1] = v;
        }
        int result = esp_codec_dev_write(dev, pcm, (int)sizeof(pcm));
        if (result != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Audio write failed at block %u: %d",
                     written_blocks, result);
            err = ESP_FAIL;
            break;
        }
        ++written_blocks;
        if (pip_sound >= 0 && !voice_busy()) break;
    }
    ESP_LOGI(TAG, "ES8311 %s blocks=%u, 16kHz stereo, MCLK=256fs",
             pip_sound >= 0 ? "Pip voice" : "880 Hz smoke",
             written_blocks);

close_codec:
    (void)esp_codec_dev_close(dev);
    /* Explicit safe PA state after codec closes, independently of codec cfg. */
    gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF);
    (void)i2s_channel_disable(tx);
    (void)i2s_del_channel(tx);
    return err;
}

#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static void pip_audio_task(void *ctx)
{
    (void)ctx;
    for (;;) {
        int sound = -1;
        if (xQueueReceive(pip_queue, &sound, portMAX_DELAY) == pdTRUE) {
            esp_err_t result = play_signal(pip_bus, sound);
            if (result != ESP_OK) {
                ESP_LOGW(TAG, "Pip voice failed: %s", esp_err_to_name(result));
            }
        }
    }
}

bool medve_audio_pip_start(i2c_master_bus_handle_t bus)
{
    if (!bus || pip_queue) return false;
    pip_bus = bus;
    pip_queue = xQueueCreate(4, sizeof(int));
    if (!pip_queue) return false;
    if (xTaskCreate(pip_audio_task, "pip_voice", 8192, NULL, 5, NULL) != pdPASS) {
        vQueueDelete(pip_queue);
        pip_queue = NULL;
        return false;
    }
    return true;
}

bool medve_audio_pip_enqueue(int sound)
{
    return pip_queue && sound >= 0 && sound < VOICE_COUNT &&
           xQueueSend(pip_queue, &sound, 0) == pdTRUE;
}
#else
bool medve_audio_pip_start(i2c_master_bus_handle_t bus)
{
    (void)bus;
    return false;
}
bool medve_audio_pip_enqueue(int sound)
{
    (void)sound;
    return false;
}
#endif
