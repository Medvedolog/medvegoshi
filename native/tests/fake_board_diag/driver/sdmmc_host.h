#pragma once
#include <stddef.h>
typedef int esp_err_t;
enum { ESP_OK=0, ESP_ERR_INVALID_SIZE=1, ESP_ERR_NO_MEM=2, ESP_FAIL=3 };
enum {
    GPIO_NUM_38=38, GPIO_NUM_40=40, GPIO_NUM_39=39,
    GPIO_NUM_41=41, GPIO_NUM_48=48, GPIO_NUM_47=47,
    SDMMC_HOST_SLOT_1=1, SDMMC_FREQ_DEFAULT=20000,
    SDMMC_SLOT_NO_CD=-1, SDMMC_SLOT_NO_WP=-1, SDMMC_SLOT_FLAG_INTERNAL_PULLUP=1,
};
typedef struct { int slot,max_freq_khz,command_timeout_ms; esp_err_t (*init)(void); } sdmmc_host_t;
typedef struct { int clk,cmd,d0,d1,d2,d3,width,cd,wp,flags; } sdmmc_slot_config_t;
esp_err_t fake_sd_host_init(void);
#define SDMMC_HOST_DEFAULT() ((sdmmc_host_t){.init=fake_sd_host_init})
esp_err_t sdmmc_host_init_slot(int slot,const sdmmc_slot_config_t *config);
esp_err_t sdmmc_host_deinit(void);
const char *esp_err_to_name(esp_err_t err);
