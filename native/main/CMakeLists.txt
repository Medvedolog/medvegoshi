# Lab blueprint is created from source Python only in an explicitly
# opt-in shadow build. No generated birth is embedded by default.
if(CONFIG_MEDVE_NATIVE_SNN_LAB)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(
        COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_snn_lab_birth.py"
          "--output" "${CMAKE_CURRENT_LIST_DIR}/snn_lab_birth.inc"
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
        RESULT_VARIABLE LAB_BIRTH_RESULT
        ERROR_VARIABLE LAB_BIRTH_ERROR
    )
    if(NOT LAB_BIRTH_RESULT EQUAL 0)
        message(FATAL_ERROR "SNN lab birth generation: ${LAB_BIRTH_ERROR}")
    endif()
    # N4F5: two source-exact but DIFFERENT immutable birth topologies.
    # This file only exists in manually opted-in dual-pet LAB builds.
    if(CONFIG_MEDVE_NATIVE_SNN_DUAL_PET_LAB)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}"
              "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_snn_lab_birth.py"
              "--seed" "1337"
              "--symbol" "medve_snn_lab_birth_ryska"
              "--output" "${CMAKE_CURRENT_LIST_DIR}/snn_lab_birth_ryska.inc"
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
            RESULT_VARIABLE RYSKA_BIRTH_RESULT
            ERROR_VARIABLE RYSKA_BIRTH_ERROR
        )
        if(NOT RYSKA_BIRTH_RESULT EQUAL 0)
            message(FATAL_ERROR "Ryska source brain birth: ${RYSKA_BIRTH_ERROR}")
        endif()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../../companion/snn.py"
        "${CMAKE_CURRENT_LIST_DIR}/../../companion/config.py")
endif()
if(CONFIG_MEDVE_NATIVE_ZOO_COMPANION)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_zoo_companion_births.py"
        --output "${CMAKE_CURRENT_BINARY_DIR}/snn_zoo_births.inc"
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
        RESULT_VARIABLE ZOO_BIRTH_RESULT ERROR_VARIABLE ZOO_BIRTH_ERROR)
    if(NOT ZOO_BIRTH_RESULT EQUAL 0)
        message(FATAL_ERROR "Zoo source birth generation failed: ${ZOO_BIRTH_ERROR}")
    endif()
    # actions.py is already tracked by snn_core. Listing it again under
    # a different relative spelling generates duplicate Ninja rules.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../components/zoo_core/zoo_catalog.c"
        "${CMAKE_CURRENT_LIST_DIR}/../../companion/snn.py"
        "${CMAKE_CURRENT_LIST_DIR}/../../companion/config.py"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_zoo_companion_births.py"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_snn_lab_birth.py"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_snn_birth.py")
endif()
if(CONFIG_MEDVE_NATIVE_PIP_AUDIO AND NOT CONFIG_MEDVE_NATIVE_MIC_LAB)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_zoo_sfx.py"
        "${CMAKE_CURRENT_BINARY_DIR}/zoo_sfx_data.inc"
        RESULT_VARIABLE ZOO_SFX_RESULT)
    if(NOT ZOO_SFX_RESULT EQUAL 0)
        message(FATAL_ERROR "Original Zoo audio generation failed: ${ZOO_SFX_RESULT}")
    endif()
    set(ZOO_SFX_SOURCES zoo_sfx.c)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../tools/gen_zoo_sfx.py"
        "${CMAKE_CURRENT_LIST_DIR}/../../ports/es3c28p_soundbank.py"
        "${CMAKE_CURRENT_LIST_DIR}/../../sons/clique.raw"
        "${CMAKE_CURRENT_LIST_DIR}/../../sons/moeda.raw")
endif()
if(CONFIG_MEDVE_NATIVE_AMOLED_V1)
    set(V1_SOURCES board_amoled_v1.c)
endif()
if(CONFIG_MEDVE_NATIVE_AMOLED_V2)
    list(APPEND V1_SOURCES board_amoled_v2.c)
endif()
if(CONFIG_MEDVE_NATIVE_AMOLED_V1_WIFI)
    list(APPEND V1_SOURCES amoled_v1_wifi.c)
endif()
idf_component_register(
    SRCS "main.c" "board_battery.c" "board_sd_diag.c" "audio_es8311.c" "audio_pip_service.c" "native_ui.c" "arcade_screen.c" "zoo_ui.c" "zoo_game_screen.c" "zoo_nvs.c" "zoo_wall_clock.c" "zoo_companion_service.c" "game_drawer.c" "game_hud.c" "ryska_screen.c" "ryska_nvs.c" "snn_brain_adapter.c" "snn_lab.c" "snn_psram.c" "medve_ru_font.c" "pip_probe.c" "pip_screen.c" "pip_maze_screen.c" "pip_flash_adapter.c" "native_storage.c" "pip_nvs.c" ${ZOO_SFX_SOURCES} ${V1_SOURCES}
    INCLUDE_DIRS "."
    PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_BINARY_DIR}"
    REQUIRES esp_adc esp_driver_sdmmc sdmmc esp_driver_gpio esp_driver_spi esp_driver_i2c heap esp_system esp_codec_dev esp_driver_i2s esp_timer lvgl pip_core zoo_core snn_core spi_flash esp_partition littlefs nvs_flash
    PRIV_REQUIRES esp_lcd esp_wifi esp_netif esp_event # Resolved before Kconfig.
)
