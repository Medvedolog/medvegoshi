#pragma once
#include "driver/i2c_master.h"
#include "amoled_v1_geometry.h"
#define MEDVE_V1_TOUCH_ADDR 0x38
#define MEDVE_V2_TOUCH_ADDR 0x15
#define MEDVE_V1_EXPANDER_ADDR 0x20
#define MEDVE_V1_PMU_ADDR 0x34

esp_err_t medve_v1_init(i2c_master_dev_handle_t *touch, i2c_master_bus_handle_t *audio_bus);
esp_err_t medve_v1_flush(int x1,int y1,int x2,int y2,const void *pixels);
