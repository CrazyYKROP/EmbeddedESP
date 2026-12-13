#pragma once

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

void relay_init(gpio_num_t gpio_num, uint32_t level);
void relay_switch(gpio_num_t gpio_num, uint32_t level);

#define relay_on(a) relay_switch(a, 1)
#define relay_off(a,b) relay_switch(a, 0)

#ifdef __cplusplus
}
#endif
