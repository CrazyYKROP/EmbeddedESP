#include "servo.h"
#include "driver/ledc.h"

static const ledc_mode_t ledcMode = LEDC_LOW_SPEED_MODE;
static const ledc_channel_t ledcOutput = LEDC_CHANNEL_0;

void servo_init(void)
{
    const ledc_timer_config_t ledcTimer = {
        .speed_mode = ledcMode, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_12_BIT, .freq_hz = 50, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t ledcChannel = {
        .gpio_num = 14, .speed_mode = ledcMode, .channel = ledcOutput, .timer_sel = LEDC_TIMER_0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledcTimer));
    ESP_ERROR_CHECK(ledc_channel_config(&ledcChannel));
}

void servo_set_angle(uint16_t u16Degrees)
{
    if (u16Degrees < 10) {
        u16Degrees = 10;
    } else if (u16Degrees > 170) {
        u16Degrees = 170;
    }
    const uint32_t u32Pulse = 500U + (u16Degrees - 10U) * 2000U / 160U;
    const uint32_t u32Duty = (u32Pulse * 4096U + 10000U) / 20000U;
    ESP_ERROR_CHECK(ledc_set_duty_and_update(ledcMode, ledcOutput, u32Duty, 0));
}
