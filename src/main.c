#include <stdio.h>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/pulse_cnt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ENC_GPIO_A 4
#define ENC_GPIO_B 5
#define gpioButton GPIO_NUM_6

static pcnt_unit_handle_t encoder_init(void)
{
    pcnt_unit_config_t unit_config = {
        .high_limit = 32000,
        .low_limit = -32000,
    };
    pcnt_unit_handle_t pcnt_unit = NULL;
    ESP_ERROR_CHECK(pcnt_new_unit(&unit_config, &pcnt_unit));

    // Апаратний фільтр брязкоту контактів енкодера
    pcnt_glitch_filter_config_t filter_config = {
        .max_glitch_ns = 5000,
    };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(pcnt_unit, &filter_config));

    pcnt_chan_config_t chan_a_config = {
        .edge_gpio_num = ENC_GPIO_A,
        .level_gpio_num = ENC_GPIO_B,
    };
    pcnt_channel_handle_t pcnt_chan_a = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &chan_a_config, &pcnt_chan_a));

    pcnt_chan_config_t chan_b_config = {
        .edge_gpio_num = ENC_GPIO_B,
        .level_gpio_num = ENC_GPIO_A,
    };
    pcnt_channel_handle_t pcnt_chan_b = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &chan_b_config, &pcnt_chan_b));

    // Налаштування квадратурного декодування (x4)
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(pcnt_chan_a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(pcnt_chan_a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(pcnt_chan_b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(pcnt_chan_b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));

    ESP_ERROR_CHECK(pcnt_unit_enable(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_start(pcnt_unit));

    return pcnt_unit;
}


static void init_pwm(void)
{
    const ledc_timer_config_t ledcServo = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_14_BIT, .freq_hz = 50, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_timer_config_t ledcBuzzer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_1,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 1800, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t ledcServoPin = {
        .gpio_num = 7, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0, .duty = 1229,
    };
    const ledc_channel_config_t ledcBuzzerPin = {
        .gpio_num = 48, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_1, .timer_sel = LEDC_TIMER_1,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledcServo));
    ESP_ERROR_CHECK(ledc_timer_config(&ledcBuzzer));
    ESP_ERROR_CHECK(ledc_channel_config(&ledcServoPin));
    ESP_ERROR_CHECK(ledc_channel_config(&ledcBuzzerPin));
}

void app_main(void)
{
    const gpio_config_t gpioButtonConfig = {
        .pin_bit_mask = 1ULL << gpioButton, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpioButtonConfig));
    init_pwm();
    const pcnt_unit_handle_t pcntEncoder = encoder_init();
    int iLastDetent = 0;
    int iAngle = 90;
    uint8_t u8Step = 10;
    bool fStable = false;
    bool fLast = false;
    uint64_t u64Changed = 0;
    uint64_t u64BeepUntil = 0;
    for (;;) {
        const uint64_t u64Now = (uint64_t)esp_timer_get_time();
        const bool fRaw = gpio_get_level(gpioButton) == 0;
        if (fRaw != fLast) {
            fLast = fRaw;
            u64Changed = u64Now;
        }
        if (fRaw != fStable && u64Now - u64Changed >= 25000) {
            fStable = fRaw;
            if (fStable) {
                u8Step = u8Step == 10 ? 5 : 10;
            }
        }
        int iEdges = 0;
        ESP_ERROR_CHECK(pcnt_unit_get_count(pcntEncoder, &iEdges));
        const int iDetent = iEdges / 4;
        if (iDetent != iLastDetent) {
            int iDelta = iDetent - iLastDetent;
            if (iDelta > 4000) {
                iDelta -= 8000;
            } else if (iDelta < -4000) {
                iDelta += 8000;
            }
            const int iTarget = iAngle + iDelta * u8Step;
            iLastDetent = iDetent;
            iAngle = iTarget < 0 ? 0 : (iTarget > 180 ? 180 : iTarget);
            const uint32_t u32Duty = 410U + (uint32_t)iAngle * 1638U / 180U;
            ESP_ERROR_CHECK(ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, u32Duty, 0));
            if (iTarget != iAngle) {
                ESP_ERROR_CHECK(ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 512, 0));
                u64BeepUntil = u64Now + 90000;
            }
            printf("angle=%d step=%u\n", iAngle, (unsigned)u8Step);
        }
        if (u64BeepUntil != 0 && u64Now >= u64BeepUntil) {
            ESP_ERROR_CHECK(ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0, 0));
            u64BeepUntil = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
