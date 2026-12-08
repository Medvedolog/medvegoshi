#include "board_sd_diag.h"
#include "board_es3c28p.h"

#include <stdatomic.h>
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

static _Atomic int state=MEDVE_SD_IDLE;
static const char *TAG="medve_sd_diag";
static void read_sector(void *unused)
{
    (void)unused;
    sdmmc_host_t host=SDMMC_HOST_DEFAULT();
    host.slot=SDMMC_HOST_SLOT_1;
    host.max_freq_khz=SDMMC_FREQ_DEFAULT;
    host.command_timeout_ms=750;
    const sdmmc_slot_config_t slot={
        .clk=BOARD_SD_CLK,.cmd=BOARD_SD_CMD,.d0=BOARD_SD_D0,.d1=BOARD_SD_D1,
        .d2=BOARD_SD_D2,.d3=BOARD_SD_D3,.width=4,
        .cd=SDMMC_SLOT_NO_CD,.wp=SDMMC_SLOT_NO_WP,
        .flags=SDMMC_SLOT_FLAG_INTERNAL_PULLUP,
    };
    void *block=heap_caps_malloc(512,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    esp_err_t err=block?host.init():ESP_ERR_NO_MEM;
    if (err==ESP_OK) {
        err=sdmmc_host_init_slot(host.slot,&slot);
        if(err==ESP_OK) {
            sdmmc_card_t card={0};
            err=sdmmc_card_init(&host,&card);
            if(err==ESP_OK)
                err=card.csd.sector_size==512?sdmmc_read_sectors(&card,block,0,1):ESP_ERR_INVALID_SIZE;
        }
        const esp_err_t cleanup=sdmmc_host_deinit();
        if(err==ESP_OK)err=cleanup;
    }
    heap_caps_free(block);
    if(err!=ESP_OK)ESP_LOGW(TAG,"Read-only LBA0: %s",esp_err_to_name(err));
    atomic_store(&state,err==ESP_OK?MEDVE_SD_READ_OK:MEDVE_SD_NO_DATA);
    vTaskDelete(NULL);
}
bool medve_sd_diag_start(void)
{
    int prior=atomic_load(&state);
    if(prior==MEDVE_SD_BUSY || !atomic_compare_exchange_strong(&state,&prior,MEDVE_SD_BUSY))return false;
    if(xTaskCreate(read_sector,"medve_sd_diag",4096,NULL,2,NULL)==pdPASS)return true;
    atomic_store(&state,MEDVE_SD_NO_DATA);
    return false;
}
medve_sd_diag_state_t medve_sd_diag_state(void)
{ return (medve_sd_diag_state_t)atomic_load(&state); }
