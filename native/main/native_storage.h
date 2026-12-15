/* Clean-install storage API; legacy layout always fails closed. */
#pragma once
#include <stdbool.h>

/* Verify exact 16MiB fresh dual-OTA + LittleFS map. No I/O writes. */
bool medve_storage_fresh_layout_valid(void);
/* Mount an existing filesystem only; never format on mount error. */
bool medve_storage_mount_fresh(void);
bool medve_storage_is_mounted(void);
typedef enum {
    MEDVE_STORAGE_IDLE,
    MEDVE_STORAGE_BUSY,
    MEDVE_STORAGE_READY,
    MEDVE_STORAGE_FAILED,
} medve_storage_provision_state_t;

/* Manual provisioning only (CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=y).
 * Queue one confirmed, asynchronous operation; true means queued, not ready.
 * The worker requires the exact layout and an entirely erased userdata.
 * An attempted flash operation cannot be repeated without a fresh boot. */
bool medve_storage_provision_start(bool confirmed);
medve_storage_provision_state_t medve_storage_provision_state(void);

/* Clean-install image only: mount or provision an entirely erased partition. */
bool medve_storage_boot_oneclick(void);
