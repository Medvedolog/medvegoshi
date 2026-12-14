/* Waveshare ESP32-S3-Touch-AMOLED-1.8 V1 only.
 * Pin map and SH8601 init: waveshareteam/waveshare_boards
 * ea1460dd27fbe620810666b599d283141ce2b08b, boards/esp32_s3_touch_amoled_1_8.
 * The vendor init table in setup_device.c is CC0-1.0.
 */
#include "board_amoled_v1.h"
#include "amoled_v1_audio_pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <stdint.h>

static const char *TAG = "amoled_v1";
static esp_lcd_panel_io_handle_t panel;
static SemaphoreHandle_t pixels_done;

static esp_err_t reg_read(i2c_master_dev_handle_t dev,uint8_t reg,uint8_t *value)
{
    return i2c_master_transmit_receive(dev,&reg,1,value,1,60);
}

static esp_err_t expander_bit(i2c_master_dev_handle_t dev,uint8_t bit,bool high)
{
    uint8_t cfg, latch;
    ESP_RETURN_ON_ERROR(reg_read(dev,3,&cfg),TAG,"expander config");
    ESP_RETURN_ON_ERROR(reg_read(dev,1,&latch),TAG,"expander latch");
    uint8_t write[]={1,(uint8_t)(high ? latch|bit : latch&~bit)};
    ESP_RETURN_ON_ERROR(i2c_master_transmit(dev,write,sizeof(write),60),TAG,"expander latch");
    write[0]=3; write[1]=cfg&~bit;
    return i2c_master_transmit(dev,write,sizeof(write),60);
}

static esp_err_t attach(i2c_master_bus_handle_t bus,uint8_t addr,i2c_master_dev_handle_t *dev)
{
    const i2c_device_config_t cfg={
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=addr,.scl_speed_hz=100000,
    };
    return i2c_master_bus_add_device(bus,&cfg,dev);
}

static bool color_done(esp_lcd_panel_io_handle_t io,esp_lcd_panel_io_event_data_t *event,void *arg)
{
    (void)io; (void)event;
    BaseType_t woken=pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)arg,&woken);
    return woken==pdTRUE;
}

static esp_err_t command(uint8_t reg,const void *data,size_t len)
{
    return esp_lcd_panel_io_tx_param(panel,medve_v1_qspi_word(0x02,reg),data,len);
}

esp_err_t medve_v1_init(i2c_master_dev_handle_t *touch, i2c_master_bus_handle_t *audio_bus)
{
    *touch=NULL;
    *audio_bus=NULL;
    const i2c_master_bus_config_t i2c={
        .i2c_port=I2C_NUM_0,.sda_io_num=GPIO_NUM_15,.scl_io_num=GPIO_NUM_14,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c,&bus),TAG,"I2C");
    esp_err_t rev=i2c_master_probe(bus,MEDVE_V2_TOUCH_ADDR,60);
    ESP_RETURN_ON_FALSE(rev==ESP_ERR_NOT_FOUND,ESP_ERR_NOT_SUPPORTED,TAG,"V2 or revision probe failed");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,MEDVE_V1_PMU_ADDR,60),TAG,"missing AXP2101");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,MEDVE_V1_EXPANDER_ADDR,60),TAG,"missing TCA9554");

    i2c_master_dev_handle_t expander, pmu;
    ESP_RETURN_ON_ERROR(attach(bus,MEDVE_V1_PMU_ADDR,&pmu),TAG,"AXP2101 device");
    uint8_t id;
    ESP_RETURN_ON_ERROR(reg_read(pmu,0x03,&id),TAG,"AXP2101 ID");
    ESP_RETURN_ON_FALSE(id==0x4a,ESP_ERR_NOT_SUPPORTED,TAG,"unexpected PMU ID");
    ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(pmu),TAG,"release PMU handle");
    ESP_RETURN_ON_ERROR(attach(bus,MEDVE_V1_EXPANDER_ADDR,&expander),TAG,"TCA9554");
    if (i2c_master_probe(bus,MEDVE_V1_TOUCH_ADDR,60)==ESP_ERR_NOT_FOUND) {
        /* Same reset circuit as vendor V1. Only touch reset may change before
           identity is established. Never write panel/PMU settings on a guess. */
        ESP_RETURN_ON_ERROR(expander_bit(expander,4,false),TAG,"touch reset");
        vTaskDelay(pdMS_TO_TICKS(20));
        ESP_RETURN_ON_ERROR(expander_bit(expander,4,true),TAG,"touch release");
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    ESP_RETURN_ON_FALSE(i2c_master_probe(bus,MEDVE_V2_TOUCH_ADDR,60)==ESP_ERR_NOT_FOUND,
                        ESP_ERR_NOT_SUPPORTED,TAG,"V2 or ambiguous touch");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,MEDVE_V1_TOUCH_ADDR,60),TAG,"FT3168 not found");
    ESP_RETURN_ON_ERROR(attach(bus,MEDVE_V1_TOUCH_ADDR,touch),TAG,"FT3168");

    /* PA held off until the optional audio owner plays sound. */
    ESP_RETURN_ON_ERROR(gpio_set_level(MEDVE_V1_AUDIO_PA,MEDVE_V1_AUDIO_PA_OFF),TAG,"mute PA latch");
    ESP_RETURN_ON_ERROR(gpio_set_direction(MEDVE_V1_AUDIO_PA,GPIO_MODE_OUTPUT),TAG,"mute PA");
    ESP_RETURN_ON_ERROR(expander_bit(expander,1,false),TAG,"panel reset");
    ESP_RETURN_ON_ERROR(expander_bit(expander,2,true),TAG,"panel power");
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_RETURN_ON_ERROR(expander_bit(expander,1,true),TAG,"panel release");
    vTaskDelay(pdMS_TO_TICKS(100));

    const spi_bus_config_t spi={
        .sclk_io_num=GPIO_NUM_11,.data0_io_num=GPIO_NUM_4,.data1_io_num=GPIO_NUM_5,
        .data2_io_num=GPIO_NUM_6,.data3_io_num=GPIO_NUM_7,
        .data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,
        .max_transfer_sz=MEDVE_V1_DMA_BYTES,.flags=SPICOMMON_BUSFLAG_QUAD,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST,&spi,SPI_DMA_CH_AUTO),TAG,"QSPI bus");
    pixels_done=xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(pixels_done,ESP_ERR_NO_MEM,TAG,"QSPI completion semaphore");
    const esp_lcd_panel_io_spi_config_t io={
        .cs_gpio_num=GPIO_NUM_12,.dc_gpio_num=-1,.spi_mode=0,
        .pclk_hz=40000000,.trans_queue_depth=1,.lcd_cmd_bits=32,.lcd_param_bits=8,
        .on_color_trans_done=color_done,.user_ctx=pixels_done,.flags.quad_mode=true,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,&io,&panel),TAG,"QSPI IO");

    static const struct {uint8_t cmd,n,wait,data[2];} init[]={
        {0x11,0,120,{0}}, {0x36,1,0,{0x00}}, {0x3a,1,0,{0x55}},
        {0x44,2,0,{0x01,0xd1}}, {0x35,1,0,{0}}, {0x53,1,10,{0x20}},
        {0x51,1,10,{0}}, {0x29,0,10,{0}}, {0x51,1,0,{0x80}},
    };
    for (unsigned i=0;i<sizeof(init)/sizeof(*init);++i) {
        ESP_RETURN_ON_ERROR(command(init[i].cmd,init[i].data,init[i].n),TAG,"SH8601 init");
        if (init[i].wait) vTaskDelay(pdMS_TO_TICKS(init[i].wait));
    }
    *audio_bus=bus;
    return ESP_OK;
}

esp_err_t medve_v1_flush(int x1,int y1,int x2,int y2,const void *pixels)
{
    uint8_t col[4],row[4];
    unsigned len;
    if (!pixels || !medve_v1_window(x1,y1,x2,y2,col,row,&len)) return ESP_ERR_INVALID_ARG;
    ESP_RETURN_ON_ERROR(command(0x2a,col,sizeof(col)),TAG,"columns");
    ESP_RETURN_ON_ERROR(command(0x2b,row,sizeof(row)),TAG,"rows");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_color(panel,medve_v1_qspi_word(0x32,0x2c),
                                                pixels,len),TAG,"pixels");
    /* LVGL may reuse its single DMA buffer only after the actual transfer.
       On timeout fail closed rather than returning that live buffer to LVGL. */
    if (xSemaphoreTake(pixels_done,pdMS_TO_TICKS(500))!=pdTRUE) {
        ESP_LOGE(TAG,"QSPI DMA completion timeout; display halted");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    return ESP_OK;
}
