idf_component_register(
    SRCS "main.c" "audio_es8311.c" "audio_pip_service.c" "native_ui.c" "zoo_ui.c" "game_drawer.c" "game_hud.c" "ryska_screen.c" "ryska_nvs.c" "snn_brain_adapter.c" "snn_psram.c" "medve_ru_font.c" "pip_probe.c" "pip_screen.c" "pip_flash_adapter.c" "native_storage.c" "pip_nvs.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c heap esp_system esp_codec_dev esp_driver_i2s esp_timer lvgl pip_core zoo_core snn_core spi_flash esp_partition littlefs nvs_flash
)
