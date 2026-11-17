#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define UART_PORT_NUM UART_NUM_1
#define UART_BAUD_RATE 115200
#define TXD_PIN GPIO_NUM_47
#define RXD_PIN GPIO_NUM_48
#define BUF_SIZE 256

static const uint8_t u8Toggle = 0xa5;

void uart_init(void)
{
    const uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT_NUM, BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT_NUM, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}


void app_main(void)
{
    ESP_ERROR_CHECK(gpio_set_direction(GPIO_NUM_0, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_pullup_en(GPIO_NUM_0));
    ESP_ERROR_CHECK(gpio_set_direction(GPIO_NUM_15, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_15, 0));
    uart_init();

    bool fLast = false;
    bool fPressed = false;
    bool fLed = false;
    TickType_t xChangedAt = xTaskGetTickCount();
    for (;;) {
        uint8_t u8Byte = 0;
        if (uart_read_bytes(UART_PORT_NUM, &u8Byte, 1, pdMS_TO_TICKS(5)) == 1 && u8Byte == u8Toggle) {
            fLed = !fLed;
            gpio_set_level(GPIO_NUM_15, fLed);
        }
        const TickType_t xNow = xTaskGetTickCount();
        const bool fRaw = gpio_get_level(GPIO_NUM_0) == 0;
        if (fRaw != fLast) {
            fLast = fRaw;
            xChangedAt = xNow;
        }
        if (fRaw != fPressed && xNow - xChangedAt >= pdMS_TO_TICKS(25)) {
            fPressed = fRaw;
            if (fPressed) {
                uart_write_bytes(UART_PORT_NUM, &u8Toggle, sizeof(u8Toggle));
            }
        }
    }
}
