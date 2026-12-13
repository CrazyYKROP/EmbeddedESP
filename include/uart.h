#pragma once

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t init_uart_8N1(uart_port_t uart_num, int baud_rate, gpio_num_t gpio_rx, gpio_num_t gpio_tx, int rx_buffer_size,
                        int tx_buffer_size, int queue_size, QueueHandle_t *uart_queue, int intr_alloc_flags);

#ifdef __cplusplus
}
#endif
