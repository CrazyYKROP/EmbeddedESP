#pragma once

#include <stdbool.h>
#include <inttypes.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define gpioButton GPIO_NUM_4
#define u32PollMs 5U
#define u32TimeFilterUs 50000U
#define u32StableUs 20000U

QueueHandle_t init_button(bool fInterrupt);
void run_raw(void);
void run_time(void);
void run_state(void);
void run_polling(void);
