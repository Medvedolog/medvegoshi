# MedveGosher Win64 — prerelease gates

State: experimental / **UNTESTED on real hardware**. No stable release tag until all acceptance gates pass.

## Automated checks (Windows workflow)

- [x] Compile and run host Python unit tests, including Cyrillic and GUI smoke.
- [x] Build PyInstaller onefile Windows x64 `MedveGosher.exe`.
- [x] Execute the **frozen executable** with `--smoke-test <path>`; assert real Tk widget tree and frozen runtime.
- [x] Validate wrong-family/Flash-size, corrupted or oversized BIN, and manual offset gates.
- [x] Simulate COM in use, USB disconnect during writing, and incomplete upgrade.
- [x] Preserve local backup on flash failure; never advertise an automatic rollback of an erased Flash.
- [x] Parse real esptool progress, expose 0–100% when available; manual baud with presets and bounds.
- [x] Build the distribution kit from **previously compiled** firmware artifacts; check SHA256.
- [x] Publish standalone EXE + SHA256 and complete ZIP + SHA256 on `medvegosher-v*` tag as GitHub prerelease.

## Hardware acceptance, still required

- [ ] Windows 10 and 11 x64, actual clean machine with no Python installed: EXE starts, enumerates USB COM, no Tk errors.
- [ ] ES3C28P full factory flash, reset, checksum, Wi-Fi provisioning, first pet boot.
- [ ] Update ES3C28P: back up user data, reflash, restore, verify preserved files.
- [ ] Deliberately unplug USB during ROM probe and during Flash write; report failure, never success. Recover with a repeated known-good factory flash; verify backup remains accessible.
- [ ] Hold COM open with another serial program, then release and retry.
- [ ] Test 115200 / 460800 / 921600, then higher custom baud only on a stable USB adapter.
- [ ] Measure pet startup time, active animation FPS, P50/P95 frame time, heap/minimum heap, and sound/UI latency on firmware-instrumented builds.
- [ ] Confirm Waveshare AMOLED V1 flash layout, partition table, full-image packaging and correct board identity on actual hardware; keep **V2 blocked**.

## AMOLED V1: deliberate safety gate

The current native artifact contains `medvegoshi-amoled-v1-experimental.bin`; its build metadata explicitly declares `installable: false`, and the kit verifier checks that. This is **not** a paired 16 MiB factory image validated for one-click flashing. Never enable factory flash merely because the chip is ESP32-S3 or SHA256 matches. To enable it, first produce a full factory image, confirm Flash capacity, expected offsets, partition/VFS structure, verify build provenance, and approve the V1-specific hardware test. Only then add a curated factory profile and tests.

## Release mechanism

The workflow creates a GitHub **prerelease** for an explicit `medvegosher-v*` tag after the frozen EXE smoke test and kit integrity gate succeed. It attaches:
- `MedveGosher.exe`
- `MedveGosher.exe.sha256`
- `MedveGosher-win64-firmware-kit-UNTESTED.zip`
- `MedveGosher-win64-firmware-kit-UNTESTED.zip.sha256`

Do not create a stable release or claim hardware certification based only on Windows CI. Firmware sources are not rebuilt when producing the flasher kit.
