#include <stdlib.h>
#include "driver/gpio.h"
#include "esp_timer.h"

static const gpio_num_t gpioFan = GPIO_NUM_47;
static const uint64_t u64PeriodUs = 60ULL * 60 * 1000000;
static const uint64_t u64OnUs = 15ULL * 60 * 1000000;
static esp_timer_handle_t timerOff;

static void stop_fan(void *pContext)
{
    (void)pContext;
    gpio_set_level(gpioFan, 0);
}

static void start_fan(void *pContext)
{
    (void)pContext;
    if (esp_timer_start_once(timerOff, u64OnUs) == ESP_OK) {
        gpio_set_level(gpioFan, 1);
    } else {
        gpio_set_level(gpioFan, 0);
    }
}

void app_main(void)
{
    if (u64OnUs == 0 || u64OnUs >= u64PeriodUs) {
        abort();
    }
    ESP_ERROR_CHECK(gpio_reset_pin(gpioFan));
    ESP_ERROR_CHECK(gpio_set_direction(gpioFan, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(gpioFan, 0));

    const esp_timer_create_args_t timerOffArgs = {.callback = stop_fan, .name = "fan off"};
    const esp_timer_create_args_t timerOnArgs = {.callback = start_fan, .name = "fan on"};
    esp_timer_handle_t timerOn;
    ESP_ERROR_CHECK(esp_timer_create(&timerOffArgs, &timerOff));
    ESP_ERROR_CHECK(esp_timer_create(&timerOnArgs, &timerOn));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timerOn, u64PeriodUs));
}
