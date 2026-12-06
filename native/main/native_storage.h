/* MedveGoshi Native fresh-install LittleFS mount gate.
 * Does not format partitions or touch legacy VFS.
 */
#pragma once
#include <stdbool.h>

bool medve_storage_mount_fresh(void);
bool medve_storage_is_mounted(void);
