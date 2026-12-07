#!/usr/bin/env python3
"""N4F3 source wiring test. Not proof of ES3C28P audio hardware."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
audio=(root/"native/main/audio_pip_service.c").read_text(encoding="utf-8")
ui=(root/"native/main/native_ui.c").read_text(encoding="utf-8")
lab=(root/"native/main/snn_lab.c").read_text(encoding="utf-8")
main=(root/"native/main/main.c").read_text(encoding="utf-8")
config=(root/"native/main/Kconfig.projbuild").read_text(encoding="utf-8")
workflow=(root/".github/workflows/build-medvegoshi-native.yml").read_text(encoding="utf-8")
assert "config MEDVE_NATIVE_MIC_LAB" in config
assert "depends on MEDVE_NATIVE_SNN_LAB && !MEDVE_NATIVE_AUDIO_SMOKE" in config
assert "default n" in config
assert "CONFIG_MEDVE_NATIVE_PIP_AUDIO || CONFIG_MEDVE_NATIVE_MIC_LAB" in audio
for token in (
    "i2s_new_channel(&cfg, &s->tx, &s->rx)",
    ".din = BOARD_I2S_DIN",
    "i2s_channel_init_std_mode(s->rx, &std)",
    ".rx_handle = s->rx",
    "ESP_CODEC_DEV_WORK_MODE_BOTH",
    "ESP_CODEC_DEV_TYPE_IN_OUT",
    "esp_codec_dev_set_in_gain(",
    "esp_codec_dev_read(s->codec,mono",
    "i2s_channel_enable(s->rx)",
    "i2s_channel_disable(s->rx)",
    "mic_consent", "mic_valid=false",
    "medve_mic_consent_set(&mic_consent,enabled)",
    "s->mic_observed_generation!=generation",
    "mic_consent.generation==generation",
    "mic_stop(s)",
    "medve_mic_amplitude_pcm16(mono,FRAMES,&amplitude)",
    "medve_audio_mic_latest(int64_t now_ms,",
    "now_ms-snapshot.sample_ms>400",
): assert token in audio, token
# esp_codec_dev_open(IN_OUT) itself enables RX; disable RX *after*
# open and before enabling acquisition on user request.
post_open=audio.index("esp_codec_dev_open(s->codec, &sample)")
disable_rx=audio.index("i2s_channel_disable(s->rx)",post_open)
mic_read=audio.index("static void mic_poll(",disable_rx)
assert post_open<disable_rx<mic_read
assert "if(i2s_channel_disable(s->rx)!=ESP_OK)" in audio
assert audio.index("esp_codec_dev_open(s->codec, &sample)") < audio.index("i2s_channel_disable(s->rx)") < audio.index("esp_codec_dev_set_in_gain(")
assert "int16_t mono[FRAMES]={0};" in audio
assert "medve_audio_mic_request(true)" in ui
assert "medve_audio_mic_request(false)" in ui
assert "mic_lab_poll(time_ms)" in ui
assert "medve_snn_lab_set_sound(reading.level,reading.sample_ms)" in ui
assert "medve_snn_lab_set_sound(uint8_t level,int64_t sample_ms)" in lab
assert "message.sample.senses.sound_level=lab.sound_level" in lab
assert "message.sample.senses.sound_event=-1" in lab
assert "ms-lab.sound_sample_ms<=400" in lab
assert "medve_audio_pip_start(bus)" in main
assert "CONFIG_MEDVE_NATIVE_MIC_LAB" in main
assert "N4F3-MIC-DUPLEX-LAB-UNTESTED" in workflow
assert "int16_t mono[FRAMES]={0};" in audio
mic_helper=ui[ui.index("static void mic_lab_poll"):ui.index("#endif",ui.index("static void mic_lab_poll"))]
assert "int16_t " not in mic_helper
assert all(token not in audio for token in ("esp_http_client", "fopen(", "esp_vfs_", "nvs_set", "esp_partition_write"))
print("OK: single-owner ES8311 RX/TX, explicit LAB consent, fresh amplitude only, no PCM persistence")
