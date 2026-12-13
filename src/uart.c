#include "uart.h"
#include "common.h"

// UART_PORT_NUM, UART_BAUD_RATE, BUF_SIZE * 2, 0, 0, NULL, 0
esp_err_t init_uart_8N1(uart_port_t uart_num, int baud_rate, gpio_num_t gpio_rx, gpio_num_t gpio_tx, int rx_buffer_size,
                        int tx_buffer_size, int queue_size, QueueHandle_t *uart_queue, int intr_alloc_flags)
{
    uart_config_t uart_config = {
        .baud_rate = baud_rate,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ERR_CHECK_RETURN(
        uart_driver_install(uart_num, rx_buffer_size, tx_buffer_size, queue_size, uart_queue, intr_alloc_flags));
    ERR_CHECK_RETURN(uart_param_config(uart_num, &uart_config));
    ERR_CHECK_RETURN(uart_set_pin(uart_num, gpio_tx, gpio_rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    return ESP_OK;
}
