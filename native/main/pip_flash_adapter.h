/* ESP-IDF read/write interface to the proposed native_store partition.
 * Deliberately not called by app_main or the UI. A matching partition must
 * exist and have exact expected layout; default build always refuses.
 */
#pragma once
#include <stdbool.h>
#include "pip_store.h"

bool medve_pip_flash_adapter_open(pip_store_io_t *out);
