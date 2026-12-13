#include "common.h"
#include "relay.h"

void relay_init(gpio_num_t gpio_num, uint32_t level)
{
    gpio_reset_pin(gpio_num);
    gpio_set_direction(gpio_num, GPIO_MODE_OUTPUT);
    gpio_set_level(gpio_num, level);
}

void relay_switch(gpio_num_t gpio_num, uint32_t level)
{
    gpio_set_level(gpio_num, level);
}
