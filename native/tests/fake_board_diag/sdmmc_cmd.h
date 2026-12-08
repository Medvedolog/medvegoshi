#include "driver/sdmmc_host.h"
typedef struct { struct { unsigned sector_size; } csd; } sdmmc_card_t;
esp_err_t sdmmc_card_init(const sdmmc_host_t *,sdmmc_card_t *);
esp_err_t sdmmc_read_sectors(sdmmc_card_t *,void *,size_t,size_t);
