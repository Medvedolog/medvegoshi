#pragma once
#include <stdbool.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

/* Hardware-unverified N1 prototype. Called only when the explicit
 * MEDVE_NATIVE_AUDIO_SMOKE Kconfig switch is enabled. */
esp_err_t medve_es8311_play_smoke(i2c_master_bus_handle_t bus);

/* Optional Pip voice path: nonblocking UI producer and dedicated task.
 * Returns false if disabled/queue full, never sends audio from LVGL task.
 */
bool medve_audio_pip_start(i2c_master_bus_handle_t bus);
bool medve_audio_pip_enqueue(int sound);
typedef enum {
    MEDVE_DIAG_AUDIO_OFF, MEDVE_DIAG_AUDIO_READY, MEDVE_DIAG_AUDIO_BUSY,
    MEDVE_DIAG_AUDIO_SENT, MEDVE_DIAG_AUDIO_ERROR
} medve_diag_audio_t;
bool medve_audio_diag_start(void);
medve_diag_audio_t medve_audio_diag_state(void);


/* N4F3 experimental ES8311 microphone. Single audio task owns I2S0
 * RX and TX. No raw PCM or speech is stored, sent over network or
 * exposed to any other task: only a computed amplitude is published.
 * Based on MIT-licensed Xiaozhi LCDWIKI 2.8 board audio implementation.
 */
#include <stdint.h>
typedef struct {
    int64_t sample_ms;
    uint8_t level;      /* 0..100 linear PCM mean amplitude, not dB SPL */
    uint16_t peak_pcm;  /* raw peak sample, 0..32768 */
    uint16_t mean_pcm;  /* absolute average PCM, 0..32768 */
} medve_audio_mic_snapshot_t;
bool medve_audio_mic_request(bool enabled);
bool medve_audio_mic_latest(int64_t now_ms,
                            medve_audio_mic_snapshot_t *out);
