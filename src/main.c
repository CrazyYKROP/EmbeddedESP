#include "driver/ledc.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

typedef struct {
    int iGpio;
    adc_channel_t adcInput;
    ledc_timer_t ledcTimer;
    ledc_channel_t ledcChannel;
    uint32_t u32Frequency;
} PwmOutput;

static const PwmOutput pwmOutputs[] = {
    {15, ADC_CHANNEL_3, LEDC_TIMER_0, LEDC_CHANNEL_0, 1000},
    {48, ADC_CHANNEL_6, LEDC_TIMER_1, LEDC_CHANNEL_1, 20000},
};

static void init_output(adc_oneshot_unit_handle_t adcHandle, const PwmOutput *pwmOutput)
{
    const adc_oneshot_chan_cfg_t adcConfig = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    const ledc_timer_config_t ledcTimer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = pwmOutput->ledcTimer, .freq_hz = pwmOutput->u32Frequency, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t ledcChannel = {
        .gpio_num = pwmOutput->iGpio, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = pwmOutput->ledcChannel, .timer_sel = pwmOutput->ledcTimer,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adcHandle, pwmOutput->adcInput, &adcConfig));
    ESP_ERROR_CHECK(ledc_timer_config(&ledcTimer));
    ESP_ERROR_CHECK(ledc_channel_config(&ledcChannel));
}

void app_main(void)
{
    const adc_oneshot_unit_init_cfg_t adcConfig = {.unit_id = ADC_UNIT_1};
    adc_oneshot_unit_handle_t adcHandle;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adcConfig, &adcHandle));

    const size_t zOutputs = sizeof(pwmOutputs) / sizeof(pwmOutputs[0]);
    for (size_t zIndex = 0; zIndex < zOutputs; ++zIndex) {
        init_output(adcHandle, &pwmOutputs[zIndex]);
    }
    for (;;) {
        for (size_t zIndex = 0; zIndex < zOutputs; ++zIndex) {
            const PwmOutput *pwmOutput = &pwmOutputs[zIndex];
            int iRaw = 0;
            adc_oneshot_read(adcHandle, pwmOutput->adcInput, &iRaw);
            const uint32_t u32Duty = (uint32_t)iRaw * 1023U / 4095U;
            ESP_ERROR_CHECK(ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, pwmOutput->ledcChannel, u32Duty, 0));
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
