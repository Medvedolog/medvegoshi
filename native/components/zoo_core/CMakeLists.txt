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
idf_component_register(SRCS "zoo_catalog.c" "ryska_art.c" "game_scene.c" "pet_hud.c" "vida_walk_sleep.c" INCLUDE_DIRS "." REQUIRES pip_core)
