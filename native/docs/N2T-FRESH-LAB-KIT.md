# N2T: ES3C28P fresh-layout laboratory bundle

## Purpose and scope

This adds a **downloadable, inspectable, LAB-ONLY set of ESP-IDF images**
for a future user-authorized first installation on LCDWIKI ES3C28P:
ESP32-S3, 16 MiB Flash, 8 MiB PSRAM, ILI9341 240x320 touch screen.

This is **not** a release, not a generic ESP32-S3 image, not a
non-destructive upgrade, and not a MedveGosher one-click firmware.
A successful CI build is not proof of correct screen colors, touch,
audio, mount behavior or save persistence on hardware.

## CI artifact and source of truth

GitHub Actions `.github/workflows/build-medvegoshi-native.yml` builds
the default legacy-compatible diagnostic firmware first. It archives that
separately. After optional firmware variants, it compiles the explicit
**fresh dual-OTA + NVS + LittleFS profile** and verifies the *actual
compiled* partition-table binary using
`native/tools/verify_partition_binary.py --profile fresh`.

Only if the fresh profile compiled and passed exact binary inspection
does `native/tools/package_fresh_lab.py` create the artifact
`medvegoshi-es3c28p-FRESH-LAB-ONLY-UNTESTED`. The lab set contains:

| File | ESP32-S3 Flash offset | Safety requirement |
| --- | --- | --- |
| `bootloader.bin` | `0x000000` | ESP image header, chip ID S3, ≤32 KiB |
| `partition-table.bin` | `0x008000` | Exactly six fresh entries; ≤4096 bytes |
| `medvegoshi_native.bin` | `0x020000` | OTA_0 app, ESP32-S3 image; ≤3 MiB |
| `FLASH-MANIFEST.json` | *not flashed* | SHA256, exact offsets and source SHA |
| `SHA256SUMS` | *not flashed* | Independent SHA256 digest list |
| `README-LAB-ONLY.txt` | *not flashed* | Destructive-install warnings |

No binaries are produced for OTA_1, NVS, otadata, PHY-init or userdata.
No attempt is made to fabricate a LittleFS image or to rewrite a former
MicroPython FAT partition.

The manifest includes:

- `board_id: lcdwiki-es3c28p`, `chip: esp32s3`,
  `flash_size_bytes: 16777216`, source commit SHA.
- `flash_profile: fresh-dual-ota-littlefs-16m` and
  `status: LAB_ONLY_UNTESTED`.
- `automatic_flash_allowed: false` and
  `destructive_partition_change: true`.
- Independent `medve_pip` and `medve_ryska` NVS namespaces.

**MedveGosher must explicitly reject using this lab artifact for its
factory/upgrade operation.** It is a three-image bench test input, not a
full 16 MiB merged factory image. A future installer needs separate
profile detection, verified full-backup policy, explicit user consent,
partition-aware write and restore strategy, and hard physical QA gates.

## Verifying the package offline

Extract the artifact and run this command from the repo root:

```bash
python3 native/tools/package_fresh_lab.py verify path/to/extracted-lab-kit
```

The verifier rejects an image from the old FAT factory layout, mismatched
chip IDs, oversized bootloader/app, modified offsets, changed files,
incorrect SHA256 sums and missing warnings. The host mutation test covers
these failure modes; it touches no serial or USB device.

## What must happen before hardware flashing

1. Confirm *physical* LCDWIKI ES3C28P board revision, Flash 16 MiB,
   PSRAM, and a known-good ROM recovery path.
2. Collect, verify and retain a **full original Flash backup**. Firmware
   and NVS files without original partition metadata are not a full
   rollback plan.
3. Establish an explicit user-approved **fresh-install procedure** for
   this incompatible new layout, with careful treatment of old FAT,
   otadata and userdata regions.
4. Verify first boot, touch orientation, display FPS, memory usage,
   save/reboot recovery of **both** pets and speaker safety.
5. Only after these tests, design a MedveGosher-native install profile
   with refusal-by-default behavior and automated restore tests.

The current default diagnostic image retains the legacy table, but its
native UI persistence is inactive. The fresh lab build can use NVS;
LittleFS is never autoformatted by normal boot, and the optional blank
provisioning is manually double-confirmed and gated by an all-0xFF scan.
