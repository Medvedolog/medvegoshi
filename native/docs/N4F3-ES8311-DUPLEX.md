# N4F3 — ES8311 MEMS microphone and speaker coexistence on ES3C28P

Status: **implemented in source**, host DSP tests; physical microphone
and full-duplex timing not yet verified.

## Tested hardware reference and attribution

Adapted the *architecture*, not the application, of
[jmlapido/xiaozhi-esp32-lcdwiki-2p8](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8),
MIT-licensed, specifically:
- `main/boards/lcdwiki-esp32-s3-2.8/config.h`
- `main/boards/lcdwiki-esp32-s3-2.8/lcdwiki-esp32-s3-2.8.cc`
- `main/audio/codecs/es8311_audio_codec.cc::CreateDuplexChannels()`

LCDWIKI target: ES8311 I2S0 16 kHz, GPIO4 MCLK, GPIO5 BCLK,
GPIO7 WS, GPIO8 TX to codec, GPIO6 RX from codec, GPIO1 amplifier
active-low. Stereo wire format, mono voice/record buffers with a codec
configured as IN_OUT. Shared I2C bus on GPIO15/16.

## Explicit operator authorization

`CONFIG_MEDVE_NATIVE_SNN_LAB=y` and
`CONFIG_MEDVE_NATIVE_MIC_LAB=y` are both required. Microphone support
defaults OFF even if the LAB is built. After `Диагностика >
Включить тест мозга`, use the separate `Включить микрофон`
button; starting the brain alone does not grant consent. The
`Выключить микрофон` button, LAB pause and worker failure revoke
the request and discard unpublished amplitude. Resume requires
a new opt-in. The audio service owns all codec and I2S operations.
The main LVGL/owner task only reads timestamped aggregate amplitude.

No raw PCM is written to NVS, LittleFS, network, display, or user files;
speech transcription is not implemented. The microphone is inactive in
the default shipping configuration.

## Cerebro semantics

Fresh real PCM16 frames generate mean-absolute amplitude, peak and a
linear normalized 0..100 `som_nivel` for the *experimental* Cerebro
input. **It is not SPL/dB.** The 400 ms freshness and explicit
`microphone_real` provenance prevent use of stale readings.

No threshold or classifier of `som_evento` exists yet; it remains -1.
The original Python brain still receives LAB-only synthetic time,
battery=100, no actual IMU, and no autonomous pet state control.
Neither neural sound nor neural audio playback is enabled.

When Pip plays its voice, raw microphone measurements are withheld
during playback and for an additional 1000 ms, preventing an obvious
feedback loop. The amplifier remains disabled except for explicit
voice transactions.

## Build and first physical bench

Actions compiles: (1) mic only (Pip speaker OFF), (2) mic+Pip voice
full duplex and optional visual-auto, both with original partitions.
The second lab variant is separately archived as
`medvegoshi-es3c28p-N4F3-MIC-DUPLEX-LAB-UNTESTED`. Verify
`SHA256SUMS`, take a full flash/NVS backup, and check the exact layout
before an app-only bench test. This is not a factory image or OTA
release; flashing a whole image is NOT authorized by this document.

On ES3C28P: verify sound level rises with a voice near the microphone;
verify silence is close to zero. Confirm brain start/resume alone leaves
the microphone off. Test explicit enable/disable, LAB pause/resume,
Pip voice playback while LAB runs, no RX samples or feedback reactions
during playback, stale/failed microphone disconnection, and no
change to NVS. Check memory/stack and LCD FPS.

## RX driver enable-state audit

The ESP codec device library enables both I2S channels when `esp_codec_dev_open`
is called for `ESP_CODEC_DEV_TYPE_IN_OUT`. N4F3 explicitly disables RX
*after* the open, before declaring the audio owner ready. The audio
owner reenables RX only on explicit microphone consent and disables it on pause.
A failure to establish the initially disabled RX state aborts audio
service initialization; no silent recording fallback is allowed.

## N4F4 — replay/stale DMA consent hardening

Fast LAB off/on between two audio task iterations now increments a
generation counter on **each actual consent transition**; repeated
disabled requests (e.g. failure polling) are idempotent. The audio
task tracks the generation and must disable its old RX channel
before accepting any new PCM. A failed RX stop is retried and no
amplitude is published until a confirmed fresh capture begins.

During Pip voice playback RX is explicitly disabled, not merely
silenced in the UI. Echo suppression for one further second still
applies after TX completes. Uninitialized tails of partial PCM
buffers are never interpreted. The ES8311 RX is disabled immediately
after the duplex codec opens, before other codec operations which
could fail. Portable C11 tests include 20,000 rapid consent toggles.
This is source-level validation; live I2S timing still requires bench.
