#include "common.h"
#include "sg90.h"

// Ініціалізація GPIO та ШІМ ---
esp_err_t sg90_init(gpio_num_t gpio_num, ledc_mode_t speed_mode, ledc_timer_t timer_num, ledc_timer_bit_t duty_resolution,
               uint32_t freq_hz, ledc_clk_cfg_t clk_cfg, ledc_channel_t channel)
{
    // ШІМ (LEDC)
    ledc_timer_config_t ledc_timer = {.speed_mode = speed_mode,
                                      .timer_num = timer_num,
                                      .duty_resolution = duty_resolution,
                                      .freq_hz = freq_hz,
                                      .clk_cfg = clk_cfg};
    ERR_CHECK_RETURN(ledc_timer_config(&ledc_timer));

    ledc_channel_config_t ledc_channel = {.speed_mode = speed_mode,
                                          .channel = channel,
                                          .timer_sel = timer_num,
                                          .intr_type = LEDC_INTR_DISABLE,
                                          .gpio_num = gpio_num,
                                          .duty = 0,
                                          .hpoint = 0};
    return ledc_channel_config(&ledc_channel);
}

void sg90_set_pwm_percent(int percent)
{
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    uint32_t duty = (8191 * percent) / 100;
    
    ledc_set_duty(SERVO_MODE, SERVO_CHANNEL, duty);
    ledc_update_duty(SERVO_MODE, SERVO_CHANNEL);
}
