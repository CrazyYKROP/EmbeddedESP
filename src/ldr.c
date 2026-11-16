#include "ldr.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static adc_oneshot_unit_handle_t adcUnit;
static adc_cali_handle_t adcCalibration;
static const adc_channel_t adcChannel = ADC_CHANNEL_8;

void ldr_init(void)
{
    const adc_oneshot_unit_init_cfg_t adcUnitConfig = {.unit_id = ADC_UNIT_1};
    const adc_oneshot_chan_cfg_t adcChannelConfig = {
        .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12,
    };
    const adc_cali_curve_fitting_config_t adcCaliConfig = {
        .unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_8,
        .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adcUnitConfig, &adcUnit));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adcUnit, adcChannel, &adcChannelConfig));
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&adcCaliConfig, &adcCalibration));
}

uint16_t ldr_read_mv(void)
{
    int iRaw = 0;
    int iMv = 0;
    ESP_ERROR_CHECK(adc_oneshot_read(adcUnit, adcChannel, &iRaw));
    ESP_ERROR_CHECK(adc_cali_raw_to_voltage(adcCalibration, iRaw, &iMv));
    return iMv > 0 ? (uint16_t)iMv : 0;
}
