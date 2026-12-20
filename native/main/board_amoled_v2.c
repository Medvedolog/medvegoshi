/*
 * Waveshare ESP32-S3-Touch-AMOLED-1.8 V2, bench only.
 * CO5300 setup values: Waveshare BSP 2.0.3 (Apache-2.0).
 * TCA9554 board sequence: Xiaozhi V2 board (MIT); see AMOLED-V2-BENCH.md.
 */
#include "board_amoled_v2.h"
#include "amoled_v1_audio_pins.h" /* same verified I2S and PA pin map, no V1 display code */
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG="amoled_v2";
static esp_lcd_panel_io_handle_t panel;
static SemaphoreHandle_t pixels_done;

enum { CST820=0x15, FT3168=0x38, TCA9554=0x20, AXP2101=0x34 };

static esp_err_t attach(i2c_master_bus_handle_t bus, uint8_t addr, i2c_master_dev_handle_t *out)
{
    const i2c_device_config_t cfg={
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=addr,.scl_speed_hz=addr==CST820?400000:100000,
    };
    return i2c_master_bus_add_device(bus,&cfg,out);
}

static esp_err_t read_register(i2c_master_dev_handle_t dev,uint8_t reg,uint8_t *out)
{
    return i2c_master_transmit_receive(dev,&reg,1,out,1,60);
}

static esp_err_t write_register(i2c_master_dev_handle_t dev,uint8_t reg,uint8_t val)
{
    uint8_t data[2]={reg,val};
    return i2c_master_transmit(dev,data,sizeof(data),60);
}

static esp_err_t panel_expander_reset(i2c_master_dev_handle_t dev)
{
    uint8_t direction, out;
    ESP_RETURN_ON_ERROR(read_register(dev,3,&direction),TAG,"expander direction");
    ESP_RETURN_ON_ERROR(read_register(dev,1,&out),TAG,"expander latch");
    /* Only P0..P2 and P4 are touched. Set the latch before enabling output. */
    ESP_RETURN_ON_ERROR(write_register(dev,1,out|7),TAG,"panel latch high");
    ESP_RETURN_ON_ERROR(write_register(dev,3,(direction|16)&~7),TAG,"panel direction");
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_RETURN_ON_ERROR(write_register(dev,1,out&~7),TAG,"panel reset");
    vTaskDelay(pdMS_TO_TICKS(300));
    ESP_RETURN_ON_ERROR(write_register(dev,1,out|7),TAG,"panel release");
    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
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

esp_err_t medve_v2_init(i2c_master_dev_handle_t *touch,i2c_master_bus_handle_t *audio_bus)
{
    *touch=NULL; *audio_bus=NULL;
    const i2c_master_bus_config_t i2c={
        .i2c_port=I2C_NUM_0,.sda_io_num=GPIO_NUM_15,.scl_io_num=GPIO_NUM_14,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c,&bus),TAG,"I2C");
    /* Refuse ambiguous hardware before writing the panel/expander or enabling PA. */
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,CST820,60),TAG,"CST820 missing (V2 required)");
    ESP_RETURN_ON_FALSE(i2c_master_probe(bus,FT3168,60)==ESP_ERR_NOT_FOUND,
                        ESP_ERR_NOT_SUPPORTED,TAG,"V1 touch or ambiguous hardware");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,TCA9554,60),TAG,"TCA9554 missing");
    i2c_master_dev_handle_t pmu,expander;
    ESP_RETURN_ON_ERROR(attach(bus,AXP2101,&pmu),TAG,"AXP2101 attach");
    uint8_t id;
    ESP_RETURN_ON_ERROR(read_register(pmu,0x03,&id),TAG,"AXP2101 ID");
    ESP_RETURN_ON_FALSE(id==0x4a,ESP_ERR_NOT_SUPPORTED,TAG,"unexpected PMU");
    ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(pmu),TAG,"AXP2101 detach");
    ESP_RETURN_ON_ERROR(attach(bus,TCA9554,&expander),TAG,"expander attach");
    ESP_RETURN_ON_ERROR(gpio_set_level(MEDVE_V1_AUDIO_PA,MEDVE_V1_AUDIO_PA_OFF),TAG,"PA mute latch");
    ESP_RETURN_ON_ERROR(gpio_set_direction(MEDVE_V1_AUDIO_PA,GPIO_MODE_OUTPUT),TAG,"PA mute");
    ESP_RETURN_ON_ERROR(panel_expander_reset(expander),TAG,"panel power/reset");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus,CST820,60),TAG,"CST820 after reset");
    ESP_RETURN_ON_ERROR(attach(bus,CST820,touch),TAG,"CST820 attach");

    const spi_bus_config_t spi={
        .sclk_io_num=GPIO_NUM_11,.data0_io_num=GPIO_NUM_4,.data1_io_num=GPIO_NUM_5,
        .data2_io_num=GPIO_NUM_6,.data3_io_num=GPIO_NUM_7,
        .data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,
        .max_transfer_sz=MEDVE_V2_DMA_BYTES,.flags=SPICOMMON_BUSFLAG_QUAD,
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

    static const struct {uint8_t op,count,ms,data[4];} init[]={
        {0x01,0,120,{0}}, {0x36,1,0,{0}}, {0x3a,1,0,{0x55}},
        {0xfe,1,0,{0}}, {0xc4,1,0,{0x80}}, {0x3a,1,0,{0x55}},
        {0x35,1,0,{0}}, {0x53,1,0,{0x20}}, {0x51,1,0,{0xff}},
        {0x63,1,0,{0xff}}, {0x2a,4,0,{0,0,1,0x6f}}, {0x2b,4,0,{0,0,1,0xbf}},
        {0x11,0,100,{0}}, {0x29,0,0,{0}},
    };
    for (size_t i=0;i<sizeof(init)/sizeof(*init);++i) {
        ESP_RETURN_ON_ERROR(command(init[i].op,init[i].data,init[i].count),TAG,"CO5300 init");
        if (init[i].ms) vTaskDelay(pdMS_TO_TICKS(init[i].ms));
    }
    *audio_bus=bus;
    ESP_LOGI(TAG,"CO5300 / CST820 bench, X gap=%d",MEDVE_V2_PANEL_X_GAP);
    return ESP_OK;
}

esp_err_t medve_v2_flush(int x1,int y1,int x2,int y2,const void *pixels)
{
    uint8_t col[4],row[4];
    unsigned bytes;
    if (!pixels || !medve_v2_window(x1,y1,x2,y2,col,row,&bytes)) return ESP_ERR_INVALID_ARG;
    ESP_RETURN_ON_ERROR(command(0x2a,col,sizeof(col)),TAG,"columns");
    ESP_RETURN_ON_ERROR(command(0x2b,row,sizeof(row)),TAG,"rows");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_color(panel,medve_v1_qspi_word(0x32,0x2c),
                                                 pixels,bytes),TAG,"pixels");
    if (xSemaphoreTake(pixels_done,pdMS_TO_TICKS(500))!=pdTRUE) {
        /* Never return a live buffer to LVGL if completion is lost. */
        ESP_LOGE(TAG,"CO5300 DMA completion timeout; display halted");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    return ESP_OK;
}
