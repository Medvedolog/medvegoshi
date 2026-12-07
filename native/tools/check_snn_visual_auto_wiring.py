#!/usr/bin/env python3
"""Check N4 visual-only authorization is wired into the production owner.

The portable C tests execute every original neural action. This source
wiring guard checks the ESP-IDF/LVGL glue without claiming hardware proof.
"""
from pathlib import Path
import re
root=Path(__file__).resolve().parents[2]
ui=(root/"native/main/native_ui.c").read_text(encoding="utf-8")
lab=(root/"native/main/snn_lab.c").read_text(encoding="utf-8")
pip=(root/"native/main/pip_screen.c").read_text(encoding="utf-8")
ryska=(root/"native/main/ryska_screen.c").read_text(encoding="utf-8")
config=(root/"native/main/Kconfig.projbuild").read_text(encoding="utf-8")
route=(root/"native/components/snn_core/snn_auto_gate.c").read_text(encoding="utf-8")
assert "depends on MEDVE_NATIVE_SNN_LAB" in config
assert "config MEDVE_NATIVE_SNN_VISUAL_AUTO" in config
assert "default n" in config
for term in ("medve_snn_lab_pause()", "medve_snn_auto_gate_start(",
             "medve_snn_auto_prepare(",
             "medve_snn_lab_owner_activity_ms_for(MEDVE_SNN_PET_PIP)",
             "medve_snn_lab_owner_activity_ms_for(MEDVE_SNN_PET_RYSKA)",
             "medve_pip_screen_auto_preview(&cue)",
             "medve_ryska_screen_auto_preview(&cue)"):
    assert term in ui, term
assert "lab_auto_enabled=false;" in ui
assert "medve_snn_lab_owner_activity_ms_for(medve_snn_pet_source_t pet)" in lab
assert "medve_snn_lab_pet_event(medve_snn_pet_source_t pet," in lab
assert "medve_snn_pet_scope_reset(&lab.pet_scope);" in lab
assert "lab.pet_scope=candidate;" in lab
assert "medve_snn_lab_pet_event(MEDVE_SNN_PET_NONE,event,ms)" in lab
# Ignore purely formatting-only newlines in production C owner event calls.
assert re.search(r"medve_snn_lab_pet_event\\(\\s*MEDVE_SNN_PET_PIP\\s*,", pip)
assert re.search(r"medve_snn_lab_pet_event\\(\\s*MEDVE_SNN_PET_RYSKA\\s*,", ryska)
for code in (pip,ryska):
    part=code[code.index("bool medve_"+("pip" if code is pip else "ryska")+
                            "_screen_auto_preview"):]
    assert "medve_game_drawer_busy" in part
    assert "preview_until_us" in part
    assert "pet_event(" not in part
    assert "_nvs_save(" not in part
    assert "medve_audio_" not in part
assert "medve_snn_route_build(action,false,&cue)" in route
assert "cue.voice=MEDVE_SNN_VOICE_NONE;" in route
assert "cue.duration_ms=1200;" in route
print("OK: default-off, owner-only real-event auto cue, no audio/save/pet effects")
