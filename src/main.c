#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"

#define ADC_UNIT           ADC_UNIT_1
#define ADC_CHANNEL        ADC_CHANNEL_3 // ADC1_CH3 is GPIO 4 on the ESP32-S3
#define ADC_ATTEN          ADC_ATTEN_DB_12 // Configures for full 0-3.3V range

static const char *TAG = "LDR_READ";


#include "driver/gpio.h"

#define u8Window 16U
#define u16Dark 1500U
#define u16Light 2200U

void app_main(void)
{
    ESP_ERROR_CHECK(gpio_set_direction(GPIO_NUM_15, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_15, 0));
    // АЦП у режимі одиночних вимірювань
    adc_oneshot_unit_handle_t adc1_handle;
    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

    // Ослаблення сигналу й розрядність АЦП
    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT, // 12-bit width for ESP32-S3
        .atten = ADC_ATTEN,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, ADC_CHANNEL, &config));


    uint16_t u16History[u8Window] = {0};
    uint32_t u32Sum = 0;
    uint8_t u8Next = 0;
    uint8_t u8Count = 0;
    bool fDark = false;
    TickType_t xWake = xTaskGetTickCount();

    for (;;) {
        int iRaw = 0;
        if (adc_oneshot_read(adc1_handle, ADC_CHANNEL, &iRaw) == ESP_OK) {
            u32Sum -= u16History[u8Next];
            u16History[u8Next] = (uint16_t)iRaw;
            u32Sum += u16History[u8Next];
            u8Next = (u8Next + 1U) % u8Window;
            if (u8Count < u8Window) {
                ++u8Count;
            }
            const uint16_t u16Mean = (uint16_t)(u32Sum / u8Count);
            if (u16Mean <= u16Dark || u16Mean >= u16Light) {
                fDark = u16Mean <= u16Dark;
                gpio_set_level(GPIO_NUM_15, fDark);
            }
            ESP_LOGI(TAG, "raw=%d sma=%u LED=%s", iRaw, (unsigned)u16Mean, fDark ? "on" : "off");
        }
        vTaskDelayUntil(&xWake, pdMS_TO_TICKS(100));
    }
}
