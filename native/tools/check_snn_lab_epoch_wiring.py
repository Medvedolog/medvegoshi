#!/usr/bin/env python3
"""Source wiring guard for the portable N3F4 generation tests.

This guards integration details not represented by the standalone C
gate test. It is not a substitute for scheduling/FreeRTOS bench tests.
"""
from pathlib import Path

root=Path(__file__).resolve().parents[2]
src=(root/"native/main/snn_lab.c").read_text(encoding="utf-8")
header=(root/"native/main/snn_lab.h").read_text(encoding="utf-8")
require={
    "worker command gate": "medve_snn_lab_command_current(",
    "worker tagged decision": ".generation=cmd.generation",
    "reader epoch gate": "medve_snn_lab_result_visible(",
    "results queue drain": "xQueueReset(lab.results)",
    "commands queue drain": "xQueueReset(lab.commands)",
    "sensor reset": "medve_snn_lab_sensor_init(&lab.sensor)",
}
for name,needle in require.items():
    if needle not in src:
        raise AssertionError(f"Missing {name}: {needle}")
if src.count("xQueueReset(lab.results)") != 2:
    raise AssertionError("Pause and resume must both clear the result queue")
if src.count("xQueueReset(lab.commands)") != 2:
    raise AssertionError("Pause and resume must both clear the command queue")
if "lab.last_sample_second=-1;" not in src:
    raise AssertionError("First-boot second initialization missing")
if src.count("lab.last_sample_second=-1;") != 1:
    raise AssertionError("Resume must not resubmit a previously processed second")
if "uint32_t generation;" not in header:
    raise AssertionError("Lab result lost its generation stamp")
print("OK: production worker/UI wired to epoch gates, queue drains and same-second safety")
