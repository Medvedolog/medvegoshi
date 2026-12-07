# N4F5 — isolated Pip and Ryska Cerebro in PSRAM

**LAB ONLY. Not a production feature. Not hardware tested.**

Original Python Companion's two independent source neural networks are
generated at build time as separate immutable MBI1 birth blueprints:

- Pip: original `Rede(seed=1)` topology/initial weights/noise.
- Ryska: original `Rede(seed=1337)` topology/initial weights/noise.

`CONFIG_MEDVE_NATIVE_SNN_LAB=y` and
`CONFIG_MEDVE_NATIVE_SNN_DUAL_PET_LAB=y` are BOTH required. Dual
mode defaults OFF. Both Cerebro owners are independently allocated
in OPI PSRAM before starting the FreeRTOS neural worker; failure of
either allocation aborts LAB rather than silently mixing pet memories.
All worker commands carry a pet ID, and tagged rewards update *only
that animal's owner*. Neural results also carry their source ID;
visual automatic reaction is refused unless result.pet matches the
currently active animal. Screen navigation selects the next pet; a
second changes only the selected brain while idle pets retain their
learned network state. The same worker task processes the queue in
order; there are no parallel neural writers or second LVGL owners.

The usual single-brain LAB continues unchanged when dual=n. Source
clock, battery SoC, missing IMU/RTC, sound-classification limitations
remain as documented in N4F3; only actual opted-in sensors carry
provenance. **Not full pet autonomy**: one displayed/selected animal
advances per second, the inactive animal is frozen for CPU budget,
and the neural network is still a visual-only shadow of the game's
persistent pet_t model. Real user brain snapshots are not loaded;
learned weights remain disposable PSRAM and are never saved to
existing NVS or legacy FAT. CAPB state import/export and verified
fresh LittleFS storage already exist as separate barriers, but are
not silently enabled or assumed to be safe on older layouts.

Native CI builds an isolated N4F5 bench application separately from
the factory-compatible build and N4F3 single-brain variant. This is
not an OTA image or a factory/first-install bundle. For a hardware
test: backup existing Flash/NVS, verify exact partition profile and
checksum, then measure heap, monotonic event ordering and both pets'
response independence by switching Pip/Ryska repeatedly.

Remaining work: explicit per-animal durable brain checkpoints and
crash recovery on fresh/approved storage, battery SoC calibration,
audio calibration/classification, game-action executor for all 100
source neural actions, and playable original Zoo for remaining 12.
