#!/usr/bin/env bash
# Build-only. No USB, flash, boot hook or deployment actions.
set -euo pipefail
if ! command -v idf.py >/dev/null 2>&1; then
  if [ -f /opt/esp/idf/export.sh ]; then
    set +u
    . /opt/esp/idf/export.sh
    set -u
  fi
fi
command -v idf.py >/dev/null 2>&1 || { echo "ESP-IDF v5.5.2 unavailable"; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK="$ROOT/build/es3c28p-native"
MP="$WORK/micropython"
OUT="$WORK/output"
MP_SHA=e0e9fbb17ed6fd06bb76e266ae554784c9c80804
SOURCE_SHA=$(git -C "$ROOT" rev-parse HEAD)
git -C "$ROOT" diff --quiet HEAD -- || { echo "Source must be committed"; exit 2; }
mkdir -p "$WORK" "$OUT"
[ ! -e "$MP" ] || { echo "Refusing to reuse stale MicroPython clone"; exit 2; }
git init -q "$MP"
git -C "$MP" remote add origin https://github.com/micropython/micropython.git
git -C "$MP" fetch -q --depth 1 origin "$MP_SHA"
git -C "$MP" -c advice.detachedHead=false checkout -q FETCH_HEAD
test "$(git -C "$MP" rev-parse HEAD)" = "$MP_SHA"
cd "$ROOT"
python3 - "$MP" <<'PY'
import sys
from pathlib import Path
from ports.prepare_firmware import PARTITIONS
root = Path(sys.argv[1])
config = root / "ports/esp32/boards/ESP32_GENERIC_S3/sdkconfig.board"
cmake = root / "ports/esp32/boards/ESP32_GENERIC_S3/mpconfigboard.cmake"
if "IDF_TARGET esp32s3" not in cmake.read_text():
    raise RuntimeError("Pinned MicroPython board changed")
if "CONFIG_ESPTOOLPY_FLASHMODE_QIO=y" not in config.read_text():
    raise RuntimeError("Pinned MicroPython flash settings changed")
config.write_text(config.read_text().rstrip() + "\n"
                  + "CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y\n"
                  + "CONFIG_PARTITION_TABLE_CUSTOM=y\n"
                  + 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions-16MiB.csv"\n')
(root/"ports/esp32/partitions-16MiB.csv").write_text(PARTITIONS)
PY
python3 -m ports.package_es3c28p_app --output "$OUT/medvegoshi-es3c28p-app-UNTESTED.zip"
make -C "$MP/mpy-cross" -j2
INDEX=$(python3 -m ports.verify_es3c28p_bundle "$OUT/medvegoshi-es3c28p-app-UNTESTED.zip" --mpy-cross "$MP/mpy-cross/build/mpy-cross")
export MEDVEGOSHI_APP_INDEX_SHA256="$INDEX"
make -C "$MP/ports/esp32" submodules
make -C "$MP/ports/esp32" -j2 BOARD=ESP32_GENERIC_S3 BOARD_VARIANT=SPIRAM_OCT USER_C_MODULES="$ROOT/ports/pip_native/micropython.cmake"
BUILT="$MP/ports/esp32/build-ESP32_GENERIC_S3-SPIRAM_OCT"
grep -Eq 'MP_QSTR_pip_native.*&pip_native_module' "$BUILT/genhdr/moduledefs.h"
grep -Eq 'MP_QSTR_medve_rgb565.*&medve_rgb565_module' "$BUILT/genhdr/moduledefs.h"
test -s "$BUILT/firmware.bin"
cp "$BUILT/firmware.bin" "$OUT/medvegoshi-es3c28p-experimental.bin"
cp "$ROOT/zoo/upstream/pip/LICENSE" "$OUT/PIP-UPSTREAM-LICENSE.txt"
python3 -m ports.verify_es3c28p_bundle "$OUT/medvegoshi-es3c28p-app-UNTESTED.zip" --firmware "$OUT/medvegoshi-es3c28p-experimental.bin"
# Assemble a single 16MiB *factory* image with raw LittleFS2 at 0x200000.
# User saves live in LittleFS2; the factory image is not an update package.
python3 -m pip install --disable-pip-version-check "littlefs-python==0.15.0"
python3 -m ports.build_es3c28p_factory \
  --app "$OUT/medvegoshi-es3c28p-app-UNTESTED.zip" \
  --firmware "$OUT/medvegoshi-es3c28p-experimental.bin" \
  --output "$OUT/medvegoshi-es3c28p-FACTORY-UNTESTED.bin"
python3 - "$OUT" "$SOURCE_SHA" "$INDEX" "$MP_SHA" <<'PY'
import json
from pathlib import Path
import sys
out, source, digest, micropython = sys.argv[1:]
data = {
    "schema_version": 1,
    "board_id": "ES3C28P",
    "target_chip": "esp32s3",
    "flash_size_bytes": 16777216,
    "factory_offset": 0,
    "board": "ES3C28P assumed, not probed",
    "status": "BUILT_NOT_HARDWARE_TESTED", "installable": False,
    "application_source_sha": source, "application_index_sha256": digest,
    "micropython_sha": micropython, "esp_idf": "v5.5.2",
    "native_modules": ["pip_native", "medve_rgb565"],
    "application_entry": "es3_game_app.py",
    "included": ["full game", "Zoo", "Russian UI", "ILI9341V",
                 "FT6336G", "ES8311 experimental", "SDMMC diagnostic",
                 "battery ADC", "WS2812", "virtual clock"],
    "microphone": "not hardware-enabled",
    "flash_install": "one-image at address 0x0, 16MiB",
    "factory_image": "medvegoshi-es3c28p-FACTORY-UNTESTED.bin",
    "filesystem": "raw LittleFS2 in vfs partition at 0x200000",
    "menu": ["Играть", "Питомцы", "Игры", "Wi-Fi", "Диагностика", "Настройки"],
    "warnings": ["No physical tests", "No automatic flashing",
                 "Factory installation replaces ALL existing data including user saves",
                 "Backup factory firmware and saves before manual flash"]
}
Path(out, "BUILD-METADATA.json").write_text(json.dumps(data, indent=2, ensure_ascii=False)+"\n")
PY
(cd "$OUT" && sha256sum medvegoshi-es3c28p-FACTORY-UNTESTED.bin \
  medvegoshi-es3c28p-experimental.bin \
  medvegoshi-es3c28p-app-UNTESTED.zip BUILD-METADATA.json \
  PIP-UPSTREAM-LICENSE.txt > SHA256SUMS)
echo "ES3C28P native firmware and full game built (HARDWARE UNTESTED)"
