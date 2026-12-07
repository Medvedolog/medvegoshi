/* N4F2: REAL, calibrated ES3C28P GPIO9 voltage telemetry.
 * The ESP-IDF ADC1 oneshot driver is only initialized in a LAB build.
 * eFuse-backed curve fitting is mandatory; no guessed raw-to-voltage
 * multiplier is permitted. ADC1 is independent of the shared I2C bus.
 */
#include "board_battery.h"
#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_BATTERY_ADC_LAB
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static const char *TAG="medve_battery";
static adc_oneshot_unit_handle_t unit;
static adc_cali_handle_t cali;
static bool ready;

bool medve_board_battery_init(void)
{
    if(ready)return true;
    if(unit)return false; /* no silent uncalibrated reuse on init error */
    const adc_oneshot_unit_init_cfg_t init={.unit_id=ADC_UNIT_1};
    esp_err_t err=adc_oneshot_new_unit(&init,&unit);
    if(err!=ESP_OK){
        ESP_LOGW(TAG,"ADC1 unavailable: %s",esp_err_to_name(err));
        return false;
    }
    const adc_oneshot_chan_cfg_t channel={
        .atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT
    };
    err=adc_oneshot_config_channel(unit,ADC_CHANNEL_8,&channel);
    if(err!=ESP_OK){
        ESP_LOGW(TAG,"GPIO9 ADC1_CH8 unavailable");
        goto fail;
    }
    const adc_cali_curve_fitting_config_t cfg={
        .unit_id=ADC_UNIT_1,.chan=ADC_CHANNEL_8,
        .atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT
    };
    err=adc_cali_create_scheme_curve_fitting(&cfg,&cali);
    if(err!=ESP_OK){
        ESP_LOGW(TAG,"No factory ADC curve calibration; voltage unknown");
        goto fail;
    }
    ready=true;
    ESP_LOGI(TAG,"ADC1_CH8 GPIO9 calibrated; divider x2; SoC unknown");
    return true;
fail:
    (void)adc_oneshot_del_unit(unit);
    unit=NULL;
    return false;
}

bool medve_board_battery_read(medve_board_battery_t *out)
{
    if(!out||!ready||!unit||!cali)return false;
    int pin_mv=0;
    if(adc_oneshot_get_calibrated_result(unit,cali,ADC_CHANNEL_8,
                                         &pin_mv)!=ESP_OK)return false;
    uint16_t cell_mv=0;
    if(!medve_battery_pin_mv_to_cell(pin_mv,&cell_mv))return false;
    const medve_board_battery_t measured={
        .millivolts=cell_mv,.calibrated=true
    };
    *out=measured;
    return true;
}
#else
bool medve_board_battery_init(void){return false;}
bool medve_board_battery_read(medve_board_battery_t *out)
{
    (void)out;
    return false;
}
#endif
