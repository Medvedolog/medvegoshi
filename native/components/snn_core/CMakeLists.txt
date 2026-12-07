# Original Companion SNN numeric loops, no MicroPython runtime on device.
# Deliberately not connected to the pet behavior scheduler until full parity.
idf_component_register(SRCS "snn_kernel.c" "snn_runtime.c" "snn_encoder.c" "snn_learning.c" INCLUDE_DIRS ".")
