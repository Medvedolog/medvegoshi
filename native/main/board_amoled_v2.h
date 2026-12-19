#pragma once
#include "driver/i2c_master.h"
#include "amoled_v2_geometry.h"

esp_err_t medve_v2_init(i2c_master_dev_handle_t *touch, i2c_master_bus_handle_t *audio_bus);
esp_err_t medve_v2_flush(int x1,int y1,int x2,int y2,const void *pixels);
