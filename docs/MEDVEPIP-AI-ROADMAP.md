# MedvePip AI — future independent ESP-IDF firmware

> **Изменение архитектуры от 2026-12-06:** основной план — единая ESP-IDF/C/C++ прошивка [MedveGoshi Native](MEDVEGOSHI-NATIVE-MIGRATION-TZ.md) для Zoo + Pip + CatWalk. Этот документ сохраняет исследование Xiaozhi и голосового AI, но отдельная прошивка MedvePip AI более не является планом по умолчанию: AI будет опциональным режимом внутри Native. Ничего из этого пока не собрано.


**Status: research / planned, no MedvePip AI BIN or hardware-proven integration.**
**Priority: after MedveGoshi ES3C28P ES8311/audio quality P0 fixes.**
Updated: 2026-12-05.

## Goal

Offer an **independent, optional firmware target** for LCDWIKI ES3C28P (ESP32-S3 / 8MB PSRAM / 16MB Flash), built on ESP-IDF + C/C++ + LVGL. Its on-device character is the real Pip-KeyPet with native eyes, emotional state and voice. A self-hosted Xiaozhi-compatible server on the owner's PC provides ASR → LLM → TTS and streams speech back, with speech/expressions synchronized.

This is **NOT** the existing MedveGoshi Zoo firmware. Do not mix OTA images, partition tables, NVS or pet-save formats. MedveGosher may eventually offer distinct, clearly labeled profiles with safe chip/version checks, full backups, warning before destructive writes and separate rollback assets.

## Sources and intended reuse

1. **Hardware and audio reference (highest immediate value):** [jmlapido/xiaozhi-esp32-lcdwiki-2p8](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8), board target `lcdwiki-esp32-s3-2.8`. [Guide](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8/blob/main/README_LCDWIKI_ESP32S3_2.8.md), [pin config](https://github.com/jmlapido/xiaozhi-esp32-lcdwiki-2p8/blob/main/main/boards/lcdwiki-esp32-s3-2.8/config.h).
2. **Xiaozhi core:** [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32). ESP-IDF tasking, Wi-Fi, Opus audio transport and wake/listening lifecycle.
3. **Authentic Pip character and UI:** [NovikovVisuals/Pip-KeyPet](https://github.com/NovikovVisuals/Pip-KeyPet). Portable upstream `ui/` C/LVGL 9.5, facial drawing, emotions, pet lifecycle, nonverbal voice, persistence and simulations. Latest reviewed upstream commit: [b505d93](https://github.com/NovikovVisuals/Pip-KeyPet/commit/b505d9393bd9b8c0b076c0ef7a4d46921db69071), titled v1.1.0; added light-sleep/80MHz, eco mode ≤20FPS, mic/BLE sleep handling and battery CSV log. [37bc39d](https://github.com/NovikovVisuals/Pip-KeyPet/commit/37bc39da2104ea8445da8605d441d1ba1456ab96) fixes mood-history flash tagging; [af52388](https://github.com/NovikovVisuals/Pip-KeyPet/commit/af523884b96bee26a99f553272e1035f8a441416) adds update screen.
4. **Existing upstream voice/face demonstration:** [TechTalkies/Xiaozhi-for-XiaoESP32S3](https://github.com/TechTalkies/Xiaozhi-for-XiaoESP32S3), [BleBarak/purple-face-watcher](https://github.com/BleBarak/purple-face-watcher), [hudrucan/xiaozhi-desk-robot](https://github.com/hudrucan/xiaozhi-desk-robot). These illustrate emotional display + Xiaozhi, **not** prebuilt ES3C28P + genuine Pip C renderer.
5. **Self-hostable server:** [xinnan-tech/xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server). ASR/LLM/TTS can run on a local computer, depending on model resources and server configuration.

Do not assert that a full ready-made “Pip C eyes + Xiaozhi + ES3C28P” exists: none was verified in this source review. Recheck upstream commit/date and license at implementation time.

## Board requirements

| Device | GPIO / settings |
|---|---|
| ILI9341 240×320 SPI | SCK12, MOSI11, MISO13, CS10, DC46, BL45; 40MHz reference |
| FT6336 / FT5x06 | I2C SDA16/SCL15, RST18, INT17 |
| ES8311 PCM16 | MCLK4, BCLK5, WS7, speaker DOUT8, mic DIN6 |
| Codec control | I2C address 0x18 |
| FM8002E PA | GPIO1 active-low |
| BOOT / RGB | GPIO0 / GPIO42 |
| Recording / speech | 16kHz mono capture; negotiated Opus stream and safe playback buffering |

## Architecture

```text
MedvePip AI firmware (ESP-IDF)
  -- ES8311 mic ADC / I2S RX -> VAD / wake or push-to-talk
  -- Wi-Fi -> Xiaozhi protocol / Opus frames -> local PC
  <- audio reply / events / expression metadata <-
  -- I2S TX -> ES8311 DAC -> FM8002E speaker
  -- LVGL (original Pip face + UI) <- emotion mapping
  -- Native Pip pet state (hunger, love, energy, sleep, moods)
  -- NVS save slots isolated from MedveGoshi, offline fallback
PC: local Xiaozhi server -> ASR -> Ollama/Qwen or llama.cpp -> TTS
```

Preserve Pip's independent offline character: disconnection must not freeze pet state, erase saves or continually record microphone data. Include microphone on/off indication, credentials storage policy and local-only network mode.

## Incremental milestones (not completed)

- **M0: audio baseline** — fix and validate MedveGoshi ES8311 speaker problems first; compare working ESP-IDF Xiaozhi 2.8 board port. Independent board boot and codec checks; log results. Block progression on distortion.
- **M1: independent firmware** — fork/pin Xiaozhi plus board support as separate target and CI build; verify ILI9341, touch, mute/PA and full-duplex audio on ES3C28P.
- **M2: original Pip UI** — upstream Pip C/LVGL renderer and engine integrated, no Zoo silhouette or Python emulator; confirm native expressions, FPS, RTC, saves and animation independent of audio.
- **M3: conversation** — manual push-to-talk → local server ASR/LLM/TTS round-trip; no permanent open mic. Opus jitter buffer, safe error handling and conversation state visuals.
- **M4: usability** — optional local wake phrase, proper audio duplex/echo handling, emotional mapping, offline mode, authenticated settings and device pairing.
- **M5: release** — reproducible ESP-IDF build, GitHub Release BIN and manifest, MedveGosher profile with explicitly separate partitions, backups and supported rollback path.

## Test/release gates

1. Real-board audio must be artifact-backed, not inferred from I2C writes or test simulator.
2. USB disconnect, Wi-Fi loss, power cut while saving and rollback must not corrupt MedveGoshi slots.
3. No embedded cloud secrets in firmware. Respect user privacy and licensing of all upstream components.
4. Pass C/LVGL simulation checks, ESP-IDF CI, full-device tests and microphone permission/indicator checks.
5. Do not claim native “full Pip” until C/LVGL draws the real original UI and acts as the active pet, not just a MicroPython tile.

## Immediate direction

**Do not divert current MedveGoshi development to the AI fork.** The most reusable finding is the already-board-adapted ES8311 driver and clock mapping. Active defect / next actions live in [ES3C28P-ES8311-XIAOZHI-AUDIO-AUDIT.md](ES3C28P-ES8311-XIAOZHI-AUDIO-AUDIT.md).
