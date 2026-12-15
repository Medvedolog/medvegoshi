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
assert post_open < disable_rx < audio.index("esp_codec_dev_set_in_gain(",disable_rx)
# Pin PA to the task even on the duplex LAB path; codec startup is silent.
session_open=audio[audio.index("static bool session_open("):post_open]
assert ".pa_pin = -1," in session_open
assert ".pa_pin = BOARD_AUDIO_PA" not in session_open
# The underlying codec device may have partially opened before reporting
# failure. Release it and its borrowed interfaces before deleting I2S.
release=audio[audio.index("static void session_release("):audio.index("static bool session_open(")]
order=("gpio_set_level(BOARD_AUDIO_PA, BOARD_AUDIO_PA_OFF)",
       "esp_codec_dev_delete(s->codec)", "audio_codec_delete_codec_if(s->codec_if)",
       "audio_codec_delete_data_if(s->data)", "audio_codec_delete_gpio_if(s->gpio)",
       "audio_codec_delete_ctrl_if(s->ctrl)", "i2s_del_channel(s->tx)")
assert list(map(release.index,order))==sorted(map(release.index,order))
assert "i2s_del_channel(s->rx)" in release
assert "i2c_del_master_bus(" not in release and "vQueueDelete(" not in release
task=audio[audio.index("static void pip_audio_task("):audio.index("bool medve_audio_pip_start(")]
assert task.count("session_release(s);")==2 and task.count("vTaskDelete(NULL)")==2
assert task.index("session_release(s);")<task.index("vTaskDelete(NULL)")
assert "int16_t mono[FRAMES]={0};" in audio
mic_button_callback=ui[ui.index("static void lab_mic_cb("):
                       ui.index("static void lab_toggle_cb(")]
stop=ui[ui.index("static void lab_mic_stop("):ui.index("static void lab_mic_cb(")]
brain=ui[ui.index("static void lab_toggle_cb("):ui.index("static void lab_poll(")]
failure=ui[ui.index("if(medve_snn_lab_failed())"):]
assert ui.count("medve_audio_mic_request(true)")==1
assert "medve_audio_mic_request(true)" in mic_button_callback
assert "medve_audio_mic_request(true)" not in brain
assert "medve_audio_mic_request(false)" in stop
assert "medve_snn_lab_clear_sound();" in stop
assert "lab_mic_enabled=false" in stop
assert "lab_mic_stop();" in brain and "lab_mic_stop();" in failure
assert "lv_obj_add_event_cb(lab_mic_button,lab_mic_cb,LV_EVENT_CLICKED,NULL)" in ui
assert 'make_label(lab_mic_button,"Включить микрофон"' in ui
assert "lv_obj_add_state(lab_mic_button,LV_STATE_DISABLED)" in ui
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
