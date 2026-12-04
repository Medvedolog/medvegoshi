# ES3C28P / ES8311 — Xiaozhi reference audit and audio recovery plan

Status: **investigation and host-side code changes, NOT hardware verified**. Priority: **P0, before AI experiments**. Scope: LCDWIKI ES3C28P, not AMOLED V1.
Updated: 2026-12-05.

## User-observed defect

- Zoo rendering is slow (5–12 FPS), and some audio is harsh, crackles or plays with uneven timing.
- A sustained 880 Hz / 800 ms diagnostic was originally a harsh square wave; it now has a sine implementation but hardware clean-playback has not been confirmed.
- The GUI's "I2S accepted data" / register readback **must not** be interpreted as "speaker is playing clean audio".

## Existing MedveGoshi paths (at time of audit)

- `ports/es3c28p_audio.py`: ES3Audio inherits `ports/amoled_v1_audio.py:V1Audio`. Audio is TX-only, 16,000 Hz, **32-bit stereo** I2S frames. A 16-bit sample goes into upper 16 bits of each 32-bit slot. No microphone capture.
- `ports/es3c28p_audio_feeder.py`: background MicroPython `_thread`, service nominally 4 ms. VM/GIL scheduling can stall under heavy Zoo rendering; `service_delays_64ms` and `max_service_gap_ms` are warning signals, **not I2S DMA underrun counters**.
- `ports/amoled_v1_audio.py`: generic effect tones use square waves, unlike the ES3C28P 880 Hz test; its codec profile was designed for the unrelated Waveshare V1 port.
- `ports/es3c28p.py`: display and I2S run concurrently; video sends 240×320×2 bytes at an SPI configuration of 40 MHz.
- Codec I2C address **0x18**, class-D amplifier **FM8002E GPIO1 active-low**. Playback pins **BCLK5, WS7, DOUT8**; codec **MCLK4**, microphone **DIN6**, control **I2C SCL15/SDA16**.
- The ES3 driver currently remaps V1 BCLK9→5, WS45→7, PA46→active-low GPIO1; its I2S API **does not configure GPIO4 MCLK**. This differs materially from the native ESP-IDF hardware implementation.
- Current ES3 codec setup rewrites a few V1 registers; it is **not a full port** of the Xiaozhi ES8311 initialization.

## Verified external reference: exact board implementation

- [jmlapido/xiaozhi-esp32-lcdwiki-2p8](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8), built on [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32).
- [Board bring-up guide](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8/blob/main/README_LCDWIKI_ESP32S3_2.8.md): author reports building, flashing, testing on a physical 2.8-inch board.
- [Board config](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8/blob/main/main/boards/lcdwiki-esp32-s3-2.8/config.h) explicitly specifies `MCLK4 BCLK5 WS7 DOUT8 DIN6`, 16 kHz input/output, ES8311 and inverted PA.
- [Xiaozhi reference ES8311 driver](https://github.com/zfkun/xiaozhi-esp32-s3/blob/main/main/audio/codecs/es8311_audio_codec.cc): separate I2S TX/RX, `esp_codec_dev`, ESP-IDF clock and PA handling.
- [Independent ESP32S3HosyondDisplay audio examples](https://github.com/pschatzmann/arduino-audio-tools/wiki/LCD-Boards-with-Audio): playback and microphone tests on this hardware family.
- [Official LCDWIKI ES3C28P schematic/user guide](https://www.lcdwiki.com/res/ES3C28P/2.8inch_IPS_ESP32-S3_ES3C28P_ES3N28P_User_Manual.pdf): codec and audio wiring. Respect board revision before asserting exact netlist.

## Likely defects, in order of investigation (hypotheses, NOT confirmed root causes)

1. **Clock architecture mismatch.** Existing MicroPython TX-only implementation does not drive MCLK4, whereas ES8311's tested ESP-IDF board profile does. Current register values that repurpose BCLK as codec clock require actual logic-analyzer and I2C verification; a readback does not establish a correct sample rate or clock jitter. Do **not** copy ESP-IDF register values into MicroPython without a valid clock.
2. **Software square-wave synthesis.** Legacy short effects / sequenced melodies render square waves, inherently rich in harmonics and perceived as harsh. Use the existing bounded sine renderer for **all ES3C28P synthesized tones** while leaving AMOLED V1 unaffected.
3. **Audio feeder scheduling / starvation.** Python and GC compete with Zoo drawing and SPI. Compare sound while idle in Home, with moving Zoo pet, and during UI curtain transition. Collect `max_service_gap_ms`, gaps >64ms, and actual `L/D/TX/GC` OSD frame times.
4. **I2S sample packing and DMA readiness.** Verify Philips slot alignment, mono duplication into left/right 32-bit slots, effective 16kHz on LRCK, BCLK around 1.024 MHz (16k×64), MCLK rate when present, no clipping or truncated writes.
5. **Amplifier DAC sequencing.** Check analog output gain, mute/unmute sequence, PA active-low control and power-up settling. Do not mask transport faults by increasing gain.

## Practical, gated recovery plan

### P0-A — Non-destructive firmware changes

- Replace square-wave *generated* tones on ES3C28P with sine; test no regression to PCM RAW/Pip synthetic C voice or to AMOLED V1.
- Keep conservative volume caps and default PA off. Never change codec clock or bring up microphone by guessing.
- Add read-only diagnostic output for codec register snapshot, I2S service scheduling gaps, and game logic/render/SPI timings. Run a fixed-length sine test and several native Pip sounds.
- Build, run host CI, then **label on-device behavior UNVERIFIED** until testing.

### P0-B — Hardware validation matrix

1. Fresh boot → silence (no pop), codec ID `FD=83, FE=11`, DAC mute/volume readback.
2. Home → diagnostic 880 Hz, 800 ms: listen for crackles/tempo drift. Capture `codec_status()` and feeder counters via USB.
3. Home → `feliz`, `amor`, native `pip happy`, short raw PCM asset; distinguish sine, C voice and file transport.
4. Zoo static vs animated, sound on/off: correlate distortion with `L/D/TX/GC` and service gaps.
5. Measure WS/LRCK/BCLK/MCLK on physical board if audio still fails. Use a scope/logic analyzer, not subjective sound labels alone.
6. USB disconnect, corrupt/missing audio file, failed codec init, volume change and PA mute should fail safely.

### P0-C — Clock-correct backend, only after measurement

If no-MCLK BCLK-derived mode proves wrong, introduce an **ES3C28P-specific native ESP-IDF I2S+ES8311 backend** (possibly as a MicroPython user C-module) with proper GPIO4 MCLK, codec init, DMA callback/task and TX/RX, rather than altering the working-but-unverified AMOLED V1 backend. The separate Xiaozhi firmware can validate hardware side by side, but **do not flash it as an automatic MedveGoshi update**; its partition layout and saved pets differ.

### Acceptance criteria

- No perceptible clicks or crackles in sine, effects, and native Pip voice, at normal volume, both in Home and during Zoo animation.
- No repeated audio-service starvation or I2S TX faults during a 60-second run under active UI load.
- Explicit hardware results with firmware SHA and saved logs. Software CI alone cannot close this defect.

## Impact on unrelated work

MedvePip AI (ESP-IDF + C/LVGL + Xiaozhi) is a **separate future firmware**, not a dependency for fixing MedveGoshi audio. See [MEDVEPIP-AI-ROADMAP.md](MEDVEPIP-AI-ROADMAP.md).
