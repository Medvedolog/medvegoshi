/*
 * MedveGoshi Native N2c: experimental persistent Pip audio session.
 *
 * One owner FreeRTOS task; one I2S TX channel and one codec device per boot.
 * No per-sound codec constructions, no repeated I2C device allocation.
 * Speaker PA follows the selected board polarity and is OFF between sounds.
 *
 * LAB ONLY: switched off in shipping/CI defaults; no hardware validation.
 */
#include "audio_es8311.h"
#include "sdkconfig.h"
#if CONFIG_MEDVE_NATIVE_AMOLED_V1 || CONFIG_MEDVE_NATIVE_AMOLED_V2
#include "amoled_v1_audio_pins.h"
#define BOARD_I2S_MCLK MEDVE_V1_AUDIO_MCLK
#define BOARD_I2S_BCLK MEDVE_V1_AUDIO_BCLK
#define BOARD_I2S_WS MEDVE_V1_AUDIO_WS
#define BOARD_I2S_DOUT MEDVE_V1_AUDIO_DOUT
#define BOARD_AUDIO_PA MEDVE_V1_AUDIO_PA
#define BOARD_AUDIO_PA_OFF MEDVE_V1_AUDIO_PA_OFF
#define BOARD_AUDIO_SAMPLE_RATE 16000
#else
#include "board_es3c28p.h"
#endif
#define BOARD_AUDIO_PA_ON (!BOARD_AUDIO_PA_OFF)
#include "audio_mic_level.h"
#include "audio_mic_consent.h"
#include "esp_timer.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include "diag_tone.h"
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "voice.h"
#include "audio_playback_tail.h"
#include "zoo_sfx.h"

#if CONFIG_MEDVE_NATIVE_PIP_AUDIO || CONFIG_MEDVE_NATIVE_MIC_LAB
static const char *TAG = "medve_pip_audio";
enum { FRAMES = MEDVE_SPEAKER_RENDER_FRAMES, MAX_BLOCKS = (BOARD_AUDIO_SAMPLE_RATE * 3 / FRAMES) + 1 };

typedef struct {
    i2s_chan_handle_t tx;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    i2s_chan_handle_t rx;
    bool mic_running; /* only audio task owns I2S0 RX */
    bool mic_failed;
    int64_t suppress_until_ms;
    uint32_t mic_errors;
    uint32_t mic_observed_generation;
    bool mic_stop_error_logged;
#endif
    esp_codec_dev_handle_t codec;
    const audio_codec_if_t *codec_if;
    const audio_codec_ctrl_if_t *ctrl;
    const audio_codec_data_if_t *data;
    const audio_codec_gpio_if_t *gpio;
    QueueHandle_t events;
    i2c_master_bus_handle_t bus;
    volatile bool ready;
    volatile bool failed;
    uint32_t played;
    uint32_t write_errors;
    uint32_t dropped;
} pip_audio_session_t;

static pip_audio_session_t session;
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static _Atomic int tone_status=MEDVE_DIAG_AUDIO_OFF;
enum { DIAG_TONE_TAG=0x2000 };
_Static_assert(BOARD_AUDIO_SAMPLE_RATE==16000,"Diagnostics requires 16 kHz audio");
#endif
#if CONFIG_MEDVE_NATIVE_MIC_LAB
static portMUX_TYPE mic_lock=portMUX_INITIALIZER_UNLOCKED;
static medve_mic_consent_t mic_consent; /* lock-protected */
static bool mic_valid;
static medve_audio_mic_snapshot_t mic_latest;
#endif

/* Runs on the same task as audio I/O, including after a partial open.
 * Keep the shared board I2C bus and the published event queue alive.
 * esp_codec_dev_delete closes the device but does not own its interfaces.
 */
static void session_release(pip_audio_session_t *s)
{
    gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF);
    if (s->codec) {
        esp_codec_dev_delete(s->codec);
        s->codec = NULL;
    }
    if (s->codec_if) {
        audio_codec_delete_codec_if(s->codec_if);
        s->codec_if = NULL;
    }
    if (s->data) {
        audio_codec_delete_data_if(s->data);
        s->data = NULL;
    }
    if (s->gpio) {
        audio_codec_delete_gpio_if(s->gpio);
        s->gpio = NULL;
    }
    if (s->ctrl) {
        audio_codec_delete_ctrl_if(s->ctrl);
        s->ctrl = NULL;
    }
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    if (s->rx) {
        /* May already be stopped by codec close, or never have run. */
        (void)i2s_channel_disable(s->rx);
        if (i2s_del_channel(s->rx) == ESP_OK) s->rx = NULL;
        else ESP_LOGE(TAG, "Failed to release I2S RX after audio error");
    }
#endif
    if (s->tx) {
        (void)i2s_channel_disable(s->tx);
        if (i2s_del_channel(s->tx) == ESP_OK) s->tx = NULL;
        else ESP_LOGE(TAG, "Failed to release I2S TX after audio error");
    }
}

/* Called only by the audio task. Construction occurs once per boot. */
static bool session_open(pip_audio_session_t *s)
{
#if CONFIG_MEDVE_NATIVE_AMOLED_V1 || CONFIG_MEDVE_NATIVE_AMOLED_V2
    /* Reuse the board's live I2C controller. No guessed PMU writes or reset. */
    if (i2c_master_probe(s->bus, MEDVE_V1_AUDIO_CODEC_I2C, 60) != ESP_OK)
        return false;
#endif
    i2s_chan_config_t cfg =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
#if !CONFIG_MEDVE_NATIVE_MIC_LAB
    cfg.dma_desc_num = MEDVE_SPEAKER_DMA_DESCRIPTORS;
    cfg.dma_frame_num = MEDVE_SPEAKER_DMA_FRAMES;
#endif
    if (gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF) != ESP_OK) return false;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    /* Source: Xiaozhi LCDWIKI. Allocate RX+TX *together* on I2S0,
     * sharing BCLK, WS, MCLK. No second competing I2S controller. */
    if (i2s_new_channel(&cfg, &s->tx, &s->rx) != ESP_OK) return false;
#else
    if (i2s_new_channel(&cfg, &s->tx, NULL) != ESP_OK) return false;
#endif

    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BOARD_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = BOARD_I2S_MCLK, .bclk = BOARD_I2S_BCLK,
            .ws = BOARD_I2S_WS, .dout = BOARD_I2S_DOUT,
#if CONFIG_MEDVE_NATIVE_MIC_LAB
            .din = BOARD_I2S_DIN,
#else
            .din = I2S_GPIO_UNUSED,
#endif
        },
    };
    std.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    if (i2s_channel_init_std_mode(s->tx, &std) != ESP_OK) return false;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    if (i2s_channel_init_std_mode(s->rx, &std) != ESP_OK) return false;
    /* RX is configured, but stays DISABLED until explicit LAB consent. */
#endif
    /* Codec init needs clocking; the PA remains disabled. */
    if (i2s_channel_enable(s->tx) != ESP_OK) return false;

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = I2C_NUM_0,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = s->bus,
    };
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = I2S_NUM_0,
        .tx_handle = s->tx,
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        .rx_handle = s->rx,
#endif
    };
    if (!(s->ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg))) return false;
    if (!(s->data = audio_codec_new_i2s_data(&i2s_cfg))) return false;
    if (!(s->gpio = audio_codec_new_gpio())) return false;

    es8311_codec_cfg_t codec_cfg = {
        .ctrl_if = s->ctrl,
        .gpio_if = s->gpio,
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
#else
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
#endif
        /* Only the audio task may enable PA for playback, even in LAB. */
        .pa_pin = -1,
        .master_mode = false,
        .use_mclk = true,
        .mclk_div = 256,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    if (!(s->codec_if = es8311_codec_new(&codec_cfg))) return false;
    esp_codec_dev_cfg_t dev_cfg = {
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
#else
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
#endif
        .codec_if = s->codec_if,
        .data_if = s->data,
    };
    s->codec = esp_codec_dev_new(&dev_cfg);
    if (!s->codec) return false;

    esp_codec_dev_sample_info_t sample = {
        .sample_rate = BOARD_AUDIO_SAMPLE_RATE,
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        /* Source Xiaozhi: mono codec samples on stereo Philips I2S bus. */
        .channel = 1,
        .channel_mask = 0,
#else
        .channel = 2,
        .channel_mask = 0x03,
#endif
        .bits_per_sample = 16,
    };
    if (esp_codec_dev_open(s->codec, &sample) != ESP_CODEC_DEV_OK) return false;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    /* IN_OUT enables RX as part of open. Disable immediately BEFORE
     * subsequent operations which may fail, and before ready/consent. */
    if(i2s_channel_disable(s->rx)!=ESP_OK){
        ESP_LOGE(TAG,"Cannot establish consent-gated MIC RX disabled state");
        return false;
    }
    s->mic_running=false;
    if (esp_codec_dev_set_in_gain(s->codec,30.0f)!=ESP_CODEC_DEV_OK) return false;
#endif
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    /* esp_codec_dev's 20 is about -40 dB, not 20% linear amplitude. */
    const float volume=55.0f;
#else
    const float volume=20.0f;
#endif
    if (esp_codec_dev_set_out_vol(s->codec, volume) != ESP_CODEC_DEV_OK) return false;

    /* Prime the I2S DMA before allowing the amplifier to switch on.
     * Hold PA disabled and stop I2S when no voice is playing. */
    gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF);
#if !CONFIG_MEDVE_NATIVE_MIC_LAB
    if (i2s_channel_disable(s->tx) != ESP_OK) return false;
#endif
    /* Shared duplex TX remains clocked but GPIO1 amplifier is OFF.
     * RX was explicitly DISABLED after codec-open so consent is real. */
    return true;
}

#if CONFIG_MEDVE_NATIVE_MIC_LAB
/* All I2S state transitions happen ONLY on the audio owner task.
 * On disable failure, never claim that RX stopped; retry every poll
 * and keep all PCM telemetry unavailable. */
static bool mic_stop(pip_audio_session_t *s)
{
    portENTER_CRITICAL(&mic_lock);
    mic_valid=false;
    portEXIT_CRITICAL(&mic_lock);
    if(!s->mic_running)return true;
    if(i2s_channel_disable(s->rx)!=ESP_OK){
        s->mic_failed=true;
        if(!s->mic_stop_error_logged){
            ESP_LOGE(TAG,"Cannot disable MIC RX: fail closed and retry");
            s->mic_stop_error_logged=true;
        }
        return false;
    }
    s->mic_running=false;
    return true;
}
#endif

#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
/* Return false on write failure; the service will fail closed. */
static bool send_pcm(pip_audio_session_t *s, const int16_t *mono)
{
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    /* Xiaozhi duplex codec opens mono PCM: send 256 mono samples. */
    void *pcm=(void *)mono;
    const int bytes=FRAMES*sizeof(int16_t);
#else
    int16_t stereo[FRAMES * 2];
    for (int i = 0; i < FRAMES; ++i) {
        stereo[2 * i] = mono[i];
        stereo[2 * i + 1] = mono[i];
    }
    void *pcm=stereo;
    const int bytes=sizeof(stereo);
#endif
    if (esp_codec_dev_write(s->codec, pcm, bytes) != ESP_CODEC_DEV_OK) {
        ++s->write_errors;
        return false;
    }
    return true;
}

#if !CONFIG_MEDVE_NATIVE_MIC_LAB
enum { ZOO_SFX_TAG=0x1000 };
_Static_assert((int)VOICE_COUNT < ZOO_SFX_TAG,"voice IDs must not collide with Zoo SFX");
static bool play_zoo_clips(pip_audio_session_t *s,unsigned events,int16_t *mono)
{
    medve_zoo_clip_t clips[2];
    const size_t count=medve_zoo_sfx_clips(events,clips);
    if (!count) return false;
    for (size_t c=0;c<count;++c)
        for (size_t i=0;i<clips[c].frames;i+=FRAMES) {
            const size_t remaining=clips[c].frames-i;
            const size_t take=remaining<FRAMES?remaining:FRAMES;
            memcpy(mono,clips[c].samples+i,take*sizeof *mono);
            memset(mono+take,0,(FRAMES-take)*sizeof *mono);
            if (!send_pcm(s,mono)) return false;
        }
    return true;
}
#endif

static bool play_event(pip_audio_session_t *s, int sound)
{
    int16_t mono[FRAMES] = {0};
    gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF);

#if CONFIG_MEDVE_NATIVE_MIC_LAB
    /* Stop physical RX while speaker is playing, instead of merely
     * hiding old amplitudes. Re-arm only after playback and consent. */
    if(!mic_stop(s))return false;
#else
    if (i2s_channel_enable(s->tx) != ESP_OK) return false;
#endif
    bool ok = send_pcm(s, mono); /* 16 ms silence preroll */
    if (ok) ok = send_pcm(s, mono);
    if (!ok) goto finish;

    if (sound==DIAG_TONE_TAG) {
        if (gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_ON) != ESP_OK) {
            ESP_LOGE(TAG,"Speaker PA enable failed");
            ok=false;
            goto finish;
        }
        for (unsigned base=0;ok && base<MEDVE_DIAG_TONE_FRAMES;base+=FRAMES) {
            for (unsigned i=0;i<FRAMES;++i) mono[i]=medve_diag_tone(base+i);
            ok=send_pcm(s,mono);
        }
    } else
#if !CONFIG_MEDVE_NATIVE_MIC_LAB
    if (sound&ZOO_SFX_TAG) {
        if (gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_ON) != ESP_OK) {
            ESP_LOGE(TAG,"Speaker PA enable failed");
            ok=false;
            goto finish;
        }
        ok=play_zoo_clips(s,(unsigned)(sound&~ZOO_SFX_TAG),mono);
    } else
#endif
    {
        voice_init(BOARD_AUDIO_SAMPLE_RATE);
        voice_set_volume(0.20f);
        voice_say(sound);
        if (gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_ON) != ESP_OK) {
            ESP_LOGE(TAG,"Speaker PA enable failed");
            ok=false;
            goto finish;
        }
        for (int i = 0; i < MAX_BLOCKS; ++i) {
            memset(mono, 0, sizeof(mono));
            (void)voice_render(mono, FRAMES);
            if (!send_pcm(s, mono)) { ok = false; break; }
            if (!voice_busy()) break;
        }
    }
    /* Successful writes enqueue samples. In speaker-only mode, send at
     * least a full I2S ring of silence to drain voice before PA/TX off.
     * Keep the unvalidated duplex bench's timing unchanged. */
    memset(mono, 0, sizeof(mono));
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    if (ok) ok = send_pcm(s, mono);
#else
    for (unsigned n = 0; ok && n < MEDVE_SPEAKER_DRAIN_BLOCKS; ++n)
        ok = send_pcm(s, mono);
#endif
    if (ok) vTaskDelay(pdMS_TO_TICKS(20));

finish:
    gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF);
#if CONFIG_MEDVE_NATIVE_MIC_LAB
    /* Discard echo and any buffered stale RX data after speaker output. */
    s->suppress_until_ms=esp_timer_get_time()/1000+1000;
#else
    if (i2s_channel_disable(s->tx) != ESP_OK) ok = false;
#endif
    return ok;
}
#endif /* CONFIG_MEDVE_NATIVE_PIP_AUDIO */

#if CONFIG_MEDVE_NATIVE_MIC_LAB
/* Only this audio owner touches RX and raw PCM. No raw samples ever cross
 * a task boundary or reach NVS, VFS, flash, network or speech recognition.
 * Invalid data are never converted into fake "silence" readings. */
static void mic_poll(pip_audio_session_t *s)
{
    bool want;
    uint32_t generation;
    portENTER_CRITICAL(&mic_lock);
    want=mic_consent.requested;
    generation=mic_consent.generation;
    if(!want)mic_valid=false;
    portEXIT_CRITICAL(&mic_lock);
    /* A stop/start could have occurred entirely while the audio
     * task was blocked by voice playback. Epoch check still detects
     * it and forces a fresh RX session. */
    if(s->mic_observed_generation!=generation){
        if(!mic_stop(s))return;
        s->mic_observed_generation=generation;
    }
    if(!want||s->mic_failed){
        (void)mic_stop(s);
        return;
    }
    if(!s->mic_running){
        if(i2s_channel_enable(s->rx)!=ESP_OK){
            s->mic_failed=true;
            ESP_LOGE(TAG,"ES8311 microphone RX enable failed");
            return;
        }
        s->mic_running=true;
    }
    int16_t mono[FRAMES]={0}; /* never interpret uninitialized tail */
    const int result=esp_codec_dev_read(s->codec,mono,(int)sizeof(mono));
    if(result!=ESP_CODEC_DEV_OK){
        if(++s->mic_errors>=8){
            s->mic_failed=true;
            portENTER_CRITICAL(&mic_lock);
            mic_valid=false;
            portEXIT_CRITICAL(&mic_lock);
            ESP_LOGE(TAG,"ES8311 PCM read failed eight times: mic disabled");
        }
        return;
    }
    s->mic_errors=0;
    medve_mic_amplitude_t amplitude;
    if(!medve_mic_amplitude_pcm16(mono,FRAMES,&amplitude))return;
    const int64_t now_ms=esp_timer_get_time()/1000;
    if(now_ms<s->suppress_until_ms)return;
    const medve_audio_mic_snapshot_t reading={
        .sample_ms=now_ms,.level=amplitude.level,
        .peak_pcm=amplitude.peak,.mean_pcm=amplitude.mean_abs
    };
    portENTER_CRITICAL(&mic_lock);
    if(mic_consent.requested &&
       mic_consent.generation==generation){
        mic_latest=reading;
        mic_valid=true;
    }
    portEXIT_CRITICAL(&mic_lock);
}
#endif

static void pip_audio_task(void *ctx)
{
    pip_audio_session_t *s = ctx;
    if (!session_open(s)) {
        s->failed = true;
        session_release(s);
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
        atomic_store(&tone_status,MEDVE_DIAG_AUDIO_ERROR);
#endif
        ESP_LOGE(TAG, "Failed to initialize persistent ES8311 session; audio disabled");
        vTaskDelete(NULL);
        return;
    }

    s->ready = true;
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    atomic_store(&tone_status,MEDVE_DIAG_AUDIO_READY);
#endif
    ESP_LOGI(TAG, "ES8311 audio owner ready; shared I2S0, PA remains off");
    for (;;) {
        int sound=-1;
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        const TickType_t delay=pdMS_TO_TICKS(40);
#else
        const TickType_t delay=portMAX_DELAY;
#endif
        if(xQueueReceive(s->events,&sound,delay)==pdTRUE){
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
            if(!play_event(s,sound)){
                s->ready=false;
                s->failed=true;
                atomic_store(&tone_status,MEDVE_DIAG_AUDIO_ERROR);
                session_release(s);
                ESP_LOGE(TAG,"Pip audio owner stopped after write failure");
                vTaskDelete(NULL);
                return;
            }
            if (sound==DIAG_TONE_TAG) atomic_store(&tone_status,MEDVE_DIAG_AUDIO_SENT);
            ++s->played;
#else
            (void)sound;
#endif
        }
#if CONFIG_MEDVE_NATIVE_MIC_LAB
        mic_poll(s);
#endif
    }
}

bool medve_audio_pip_start(i2c_master_bus_handle_t bus)
{
    if (!bus || session.events || session.failed) return false;
    session.bus = bus;
    session.events = xQueueCreate(4, sizeof(int));
    if (!session.events) return false;
    if (xTaskCreate(pip_audio_task, "pip_voice", 8192, &session, 5, NULL) != pdPASS) {
        vQueueDelete(session.events);
        session.events = NULL;
        return false;
    }
    return true;
}

#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
static bool enqueue_audio(int sound)
{
    if (!session.ready || session.failed) return false;
    if (xQueueSend(session.events, &sound, 0) != pdTRUE) {
        ++session.dropped;
        return false;
    }
    return true;
}
bool medve_audio_pip_enqueue(int sound)
{
    return sound>=0 && sound<VOICE_COUNT && enqueue_audio(sound);
}
#else
bool medve_audio_pip_enqueue(int sound){(void)sound;return false;}
#endif

#if CONFIG_MEDVE_NATIVE_MIC_LAB
bool medve_audio_mic_request(bool enabled)
{
    if(!session.events||session.failed)return false;
    portENTER_CRITICAL(&mic_lock);
    (void)medve_mic_consent_set(&mic_consent,enabled);
    mic_valid=false; /* do not reuse pre-consent or pre-resume samples */
    portEXIT_CRITICAL(&mic_lock);
    return true;
}
bool medve_audio_mic_latest(int64_t now_ms,
                            medve_audio_mic_snapshot_t *out)
{
    if(!out||now_ms<0||session.failed)return false;
    bool valid;
    medve_audio_mic_snapshot_t snapshot;
    portENTER_CRITICAL(&mic_lock);
    valid=mic_consent.requested&&mic_valid;
    snapshot=mic_latest;
    portEXIT_CRITICAL(&mic_lock);
    if(!valid||snapshot.sample_ms<0||now_ms<snapshot.sample_ms||
       now_ms-snapshot.sample_ms>400)return false;
    *out=snapshot;
    return true;
}
#else
bool medve_audio_mic_request(bool enabled){(void)enabled;return false;}
bool medve_audio_mic_latest(int64_t now_ms,
                            medve_audio_mic_snapshot_t *out)
{
    (void)now_ms;(void)out;return false;
}
#endif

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
bool medve_audio_mic_request(bool enabled){(void)enabled;return false;}
bool medve_audio_mic_latest(int64_t now_ms,
                            medve_audio_mic_snapshot_t *out)
{
    (void)now_ms;(void)out;return false;
}
#endif


bool medve_audio_zoo_enqueue(unsigned events)
{
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO && !CONFIG_MEDVE_NATIVE_MIC_LAB
    return medve_zoo_sfx_valid(events) && enqueue_audio(ZOO_SFX_TAG|(int)events);
#else
    (void)events;
    return false;
#endif
}

medve_diag_audio_t medve_audio_diag_state(void)
{
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    return (medve_diag_audio_t)atomic_load(&tone_status);
#else
    return MEDVE_DIAG_AUDIO_OFF;
#endif
}
bool medve_audio_diag_start(void)
{
#if CONFIG_MEDVE_NATIVE_PIP_AUDIO
    int prior=atomic_load(&tone_status);
    if ((prior!=MEDVE_DIAG_AUDIO_READY && prior!=MEDVE_DIAG_AUDIO_SENT) ||
        !atomic_compare_exchange_strong(&tone_status,&prior,MEDVE_DIAG_AUDIO_BUSY))
        return false;
    if (enqueue_audio(DIAG_TONE_TAG)) return true;
    int busy=MEDVE_DIAG_AUDIO_BUSY;
    (void)atomic_compare_exchange_strong(&tone_status,&busy,prior);
#endif
    return false;
}
