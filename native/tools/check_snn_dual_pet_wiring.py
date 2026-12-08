#!/usr/bin/env python3
"""N4F5 static source routing checks, not ESP32 hardware validation."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
lab=(root/"native/main/snn_lab.c").read_text(encoding="utf-8")
head=(root/"native/main/snn_lab.h").read_text(encoding="utf-8")
pip=(root/"native/main/pip_screen.c").read_text(encoding="utf-8")
ryska=(root/"native/main/ryska_screen.c").read_text(encoding="utf-8")
ui=(root/"native/main/native_ui.c").read_text(encoding="utf-8")
cmake=(root/"native/main/CMakeLists.txt").read_text(encoding="utf-8")
kconfig=(root/"native/main/Kconfig.projbuild").read_text(encoding="utf-8")
gen=(root/"native/tools/gen_snn_lab_birth.py").read_text(encoding="utf-8")
flow=(root/".github/workflows/build-medvegoshi-native.yml").read_text(encoding="utf-8")
assert "config MEDVE_NATIVE_SNN_DUAL_PET_LAB" in kconfig
assert "depends on MEDVE_NATIVE_SNN_LAB" in kconfig
assert "default n" in kconfig
assert '"--seed" "1337"' in cmake
assert '"--symbol" "medve_snn_lab_birth_ryska"' in cmake
assert "content(seed=1,symbol=" in gen
for token in (
    '#include "snn_lab_birth_ryska.inc"',
    "medve_snn_lab_birth_ryska,MEDVE_SNN_LAB_BIRTH_RYSKA_BYTES",
    "medve_native_snn_psram_create(",
    "medve_snn_owner_destroy(ryska)",
    "medve_snn_pet_brain_route(",
    "cmd.pet,MEDVE_SNN_PET_PIP,lab.owner,ryska_owner,dual,",
    ".pet=resolved,",
    ".pet=lab.selected_pet",
    ".event=event,.pet=target",
    "lab.selected_pet=pet;",
    "medve_snn_lab_select_pet(medve_snn_pet_source_t pet)",
    "medve_snn_owner_used_bytes(lab.ryska_owner)",
): assert token in lab, token
assert "medve_snn_pet_source_t pet;" in head
assert "medve_snn_lab_select_pet(MEDVE_SNN_PET_PIP)" in pip
assert "medve_snn_lab_select_pet(MEDVE_SNN_PET_RYSKA)" in ryska
assert "result.pet==MEDVE_SNN_PET_PIP" in ui
assert "result.pet==MEDVE_SNN_PET_RYSKA" in ui
assert "medve_snn_dual_touch_read(&lab.dual_touch,owner," in lab
assert "medve_snn_dual_touch_sample(&lab.dual_touch,message.pet," in lab
assert "reset_touch_sensors();" in lab
assert "lv_screen_active()==screen_pip" in ui
assert "medve_ryska_screen_is_active()" in ui
assert "medve_snn_lab_touch(visible_pet," in ui
# Waking via the face never reaches the optional brain's explicit poke event.
face=pip.split("static void on_face_tap(",1)[1].split("static void on_face_contact(",1)[0]
before_poke,awake=face.split("MEDVE_PIP_CARE_POKE",1)
assert "if(pet.asleep){" in before_poke and "MEDVE_PIP_CARE_WAKE,INT64_C(2500000)" in before_poke
assert "return;" in before_poke and "MEDVE_EVENT_TOQUE" not in before_poke
assert "MEDVE_EVENT_TOQUE" in awake
contact=pip.split("static void on_face_contact(",1)[1].split("static void on_bed(",1)[0]
assert "LV_EVENT_CLICKED" not in contact and "on_face_tap, LV_EVENT_CLICKED" not in pip
assert "if (medve_pip_face_tap_release(&face_tap,now)) on_face_tap();" in contact
assert "medve_pip_face_gaze(&face_tap,FACE_W,FACE_H,&look_x,&look_y)" in pip
tick=pip.split("static void timer_cb(",1)[1].split("static void on_pet(",1)[0]
assert tick.index("if (!pet.asleep)")<tick.index("medve_pip_face_stroke_frame")<tick.index("if (gesture.stroke)")<tick.index("PET_STROKE")
assert tick.index("medve_pip_face_tap_cancel")<tick.index("medve_pip_face_stroke_frame")
for e in ("PRESSED","PRESSING","RELEASED","PRESS_LOST","SCREEN_UNLOAD_START"):
    assert f"on_face_contact, LV_EVENT_{e}, NULL)" in pip,e
assert "N4F5-DUAL-PET-MIC-LAB-UNTESTED" in flow
assert all(token not in lab for token in ("nvs_set", "esp_partition_write", "esp_littlefs_format", "fopen("))
print("OK: dual isolated source-born Pip/Ryska Cerebro, per-pet results, no fallback or flash writes")
