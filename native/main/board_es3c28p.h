/* LCDWIKI ES3C28P rev 2.8 hardware contract.
 * Matches the separately maintained jmlapido/xiaozhi-esp32-lcdwiki-2p8
 * board config; do not silently substitute Waveshare board pin maps.
 */
#pragma once

#define BOARD_LCD_WIDTH 240
#define BOARD_LCD_HEIGHT 320
#define BOARD_LCD_SPI_HZ 40000000
#define BOARD_LCD_SPI_HOST SPI2_HOST
#define BOARD_LCD_SCK GPIO_NUM_12
#define BOARD_LCD_MOSI GPIO_NUM_11
#define BOARD_LCD_MISO GPIO_NUM_13
#define BOARD_LCD_CS GPIO_NUM_10
#define BOARD_LCD_DC GPIO_NUM_46
#define BOARD_LCD_BACKLIGHT GPIO_NUM_45

#define BOARD_I2C_SCL GPIO_NUM_15
#define BOARD_I2C_SDA GPIO_NUM_16
#define BOARD_TOUCH_ADDR 0x38
#define BOARD_TOUCH_RST GPIO_NUM_18
#define BOARD_TOUCH_INT GPIO_NUM_17
#define BOARD_CODEC_ADDR 0x18
#define BOARD_AUDIO_PA GPIO_NUM_1
#define BOARD_AUDIO_PA_OFF 1 /* FM8002E active-low */

#define BOARD_I2S_MCLK GPIO_NUM_4
#define BOARD_I2S_BCLK GPIO_NUM_5
#define BOARD_I2S_WS GPIO_NUM_7
#define BOARD_I2S_DOUT GPIO_NUM_8
#define BOARD_I2S_DIN GPIO_NUM_6
#define BOARD_AUDIO_SAMPLE_RATE 16000
/* On-board battery resistor divider 200k/200k; ADC1 channel 8. */
#define BOARD_BATTERY_ADC_GPIO GPIO_NUM_9

/* Original ports/es3c28p.py read-only 4-bit SDMMC slot. */
#define BOARD_SD_CLK GPIO_NUM_38
#define BOARD_SD_CMD GPIO_NUM_40
#define BOARD_SD_D0  GPIO_NUM_39
#define BOARD_SD_D1  GPIO_NUM_41
#define BOARD_SD_D2  GPIO_NUM_48
#define BOARD_SD_D3  GPIO_NUM_47
