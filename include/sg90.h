#pragma once

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"

// --- Налаштування ШІМ для SG90 (50 Гц) ---
#define SERVO_TIMER LEDC_TIMER_0
#define SERVO_MODE LEDC_LOW_SPEED_MODE
#define SERVO_CHANNEL LEDC_CHANNEL_0
#define SERVO_DUTY_RES LEDC_TIMER_13_BIT // 0..8191
#define SERVO_FREQ_HZ 50                 // Період 20 мс (20000 мкс)

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t sg90_init(gpio_num_t gpio_num, ledc_mode_t speed_mode, ledc_timer_t timer_num, ledc_timer_bit_t duty_resolution,
               uint32_t freq_hz, ledc_clk_cfg_t clk_cfg, ledc_channel_t channel);
void sg90_set_pwm_percent(int percent);

#ifdef __cplusplus
}
#endif
