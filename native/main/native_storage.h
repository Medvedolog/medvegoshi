/* Clean-install storage API; legacy layout always fails closed. */
#pragma once
#include <stdbool.h>

/* Verify exact 16MiB fresh dual-OTA + LittleFS map. No I/O writes. */
bool medve_storage_fresh_layout_valid(void);
/* Mount an existing filesystem only; never format on mount error. */
bool medve_storage_mount_fresh(void);
bool medve_storage_is_mounted(void);
/* Destructive operation: only when explicitly user-confirmed AND the
 * entire userdata region is verified 0xFF (never previously provisioned).
 * Compiled out unless CONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=y.
 * Not invoked automatically on boot. */
bool medve_storage_provision_blank(bool user_confirmed);

/* Clean-install image only: mount or provision an entirely erased partition. */
bool medve_storage_boot_oneclick(void);
