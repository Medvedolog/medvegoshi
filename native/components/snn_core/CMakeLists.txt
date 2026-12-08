# Compile the original Python action catalogue to C ON THE BUILD HOST.
# No MicroPython/Python parser or other runtime logic is shipped on ESP32.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_snn_actions_catalog.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../.."
    RESULT_VARIABLE ACTIONS_GEN_RESULT
    ERROR_VARIABLE ACTIONS_GEN_ERROR
)
if(NOT ACTIONS_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Original 100-action catalogue generation failed: ${ACTIONS_GEN_ERROR}")
endif()
execute_process(
    COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_snn_expression.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../.."
    RESULT_VARIABLE EXPRESSIONS_GEN_RESULT
    ERROR_VARIABLE EXPRESSIONS_GEN_ERROR
)
if(NOT EXPRESSIONS_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Original action expression generation failed: ${EXPRESSIONS_GEN_ERROR}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/../../../companion/actions.py"
    "${CMAKE_CURRENT_LIST_DIR}/../../../companion/expressao.py")
# Original Companion SNN numeric loops, no MicroPython runtime on device.
# Deliberately not connected to the pet behavior scheduler until full parity.
idf_component_register(SRCS "snn_kernel.c" "snn_runtime.c" "snn_encoder.c" "snn_learning.c" "brain_codec.c" "brain_store.c" "snn_actions.c" "snn_clock.c" "snn_reward.c" "snn_drives.c" "snn_cerebro.c" "snn_birth.c" "snn_owner.c" "snn_expression.c" "snn_lab_sensor.c" "snn_action_route.c" "snn_auto_gate.c" "snn_perf.c" "snn_zoo_companion.c" INCLUDE_DIRS ".")
