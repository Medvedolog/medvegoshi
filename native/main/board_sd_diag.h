#pragma once
#include <stdbool.h>
typedef enum {
    MEDVE_SD_IDLE, MEDVE_SD_BUSY, MEDVE_SD_READ_OK, MEDVE_SD_NO_DATA
} medve_sd_diag_state_t;
/* On-demand SDMMC LBA0 read only. Never mounts, writes or retains sector data. */
bool medve_sd_diag_start(void);
medve_sd_diag_state_t medve_sd_diag_state(void);
