# Ryska frames are compiled from the original Python artwork ON THE BUILD HOST.
# Firmware contains only a C geometry table, with no Python interpreter.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_ryska_frames.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../.."
    RESULT_VARIABLE RYSKA_GENERATE_RESULT
    ERROR_VARIABLE RYSKA_GENERATE_ERROR
)
if(NOT RYSKA_GENERATE_RESULT EQUAL 0)
    message(FATAL_ERROR "Ryska source-to-C generation failed: ${RYSKA_GENERATE_ERROR}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/animals/ryska/face.py")
# The same checked-in MicroPython source art becomes RGB565 data at build time.
file(GLOB_RECURSE ZOO_ART_ACTORS
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/animals/*.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/animals/*.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/../../../desenho.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../font_ru.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/registry.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/sprites.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../zoo/giraffe/face.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_zoo_art.py"
    ${ZOO_ART_ACTORS})
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_zoo_art.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../.."
    RESULT_VARIABLE ZOO_ART_RESULT
    ERROR_VARIABLE ZOO_ART_ERROR
)
if(NOT ZOO_ART_RESULT EQUAL 0)
    message(FATAL_ERROR "Zoo source-to-RGB565 generation failed: ${ZOO_ART_ERROR}")
endif()
idf_component_register(SRCS "zoo_catalog.c" "ryska_art.c" "game_scene.c" "pet_hud.c"
    "vida_walk_sleep.c" "vida_companion_motion.c" "zoo_lifecycle.c" "zoo_art.c" "zoo_care.c" "zoo_save.c" "zoo_explore.c"
    INCLUDE_DIRS "." REQUIRES pip_core)
