#pragma once
#include "driver/i2c_master.h"
#include "driver/spi_master.h"

/* Runs the single LVGL task in app_main, never returns.
 * LCD, touch and codec have already been initialized/probed by board layer.
 */
void medve_native_ui_run(spi_device_handle_t spi, i2c_master_dev_handle_t touch);
