#include "driver/uart.h"
#include "esp_adc/adc_continuous.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>


#include <inttypes.h>
#include "driver/uhci.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "soc/soc_caps.h"

#define ADC_UNIT ADC_UNIT_1
#define ADC_CHANNEL ADC_CHANNEL_3
#define ADC_ATTEN ADC_ATTEN_DB_12
#define ADC_BIT_WIDTH SOC_ADC_DIGI_MAX_BITWIDTH
#define ADC_SAMPLE_FREQ_HZ 20000
#define READ_LEN 256
#define uartOutput UART_NUM_1

DMA_ATTR static uint8_t u8UartBuffer[48];

static TaskHandle_t s_task_handle;

// Обробник заповнення DMA-буфера АЦП
static bool IRAM_ATTR s_conv_done_cb(adc_continuous_handle_t handle, const adc_continuous_evt_data_t *edata,
                                     void *user_data)
{
    BaseType_t mustYield = pdFALSE;
    vTaskNotifyGiveFromISR(s_task_handle, &mustYield);
    return (mustYield == pdTRUE);
}

// Ініціалізація ADC у безперервному режимі (GDMA)
static void init_adc_dma(adc_continuous_handle_t *out_handle)
{
    adc_continuous_handle_t handle = NULL;

    adc_continuous_handle_cfg_t adc_config = {
        .max_store_buf_size = 1024,
        .conv_frame_size = READ_LEN,
    };
    ESP_ERROR_CHECK(adc_continuous_new_handle(&adc_config, &handle));

    adc_continuous_config_t dig_cfg = {
        .sample_freq_hz = ADC_SAMPLE_FREQ_HZ,
        .conv_mode = ADC_CONV_SINGLE_UNIT_1,
        .format = ADC_DIGI_OUTPUT_FORMAT_TYPE2, // Формат TYPE2 обов'язковий для ESP32-S3
    };

    adc_digi_pattern_config_t adc_pattern = {
        .atten = ADC_ATTEN,
        .channel = ADC_CHANNEL,
        .unit = ADC_UNIT,
        .bit_width = ADC_BIT_WIDTH,
    };

    dig_cfg.pattern_num = 1;
    dig_cfg.adc_pattern = &adc_pattern;
    ESP_ERROR_CHECK(adc_continuous_config(handle, &dig_cfg));

    adc_continuous_evt_cbs_t cbs = {
        .on_conv_done = s_conv_done_cb,
    };
    ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(handle, &cbs, NULL));

    *out_handle = handle;
}


static uhci_controller_handle_t init_uart_dma(void)
{
    const uart_config_t uartConfig = {
        .baud_rate = 115200, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(uartOutput, &uartConfig));
    ESP_ERROR_CHECK(uart_set_pin(uartOutput, 47, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    const uhci_controller_config_t uhciConfig = {
        .uart_port = uartOutput, .tx_trans_queue_depth = 1,
        .max_transmit_size = sizeof(u8UartBuffer), .max_receive_internal_mem = 64,
        .rx_eof_flags.idle_eof = true,
    };
    uhci_controller_handle_t uhciOutput;
    ESP_ERROR_CHECK(uhci_new_controller(&uhciConfig, &uhciOutput));
    return uhciOutput;
}

void app_main(void)
{
    s_task_handle = xTaskGetCurrentTaskHandle();
    const uhci_controller_handle_t uhciOutput = init_uart_dma();
    adc_continuous_handle_t adcSampler = NULL;
    init_adc_dma(&adcSampler);
    ESP_ERROR_CHECK(adc_continuous_start(adcSampler));

    uint8_t u8Buffer[READ_LEN];
    uint64_t u64NextLog = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t u32Bytes = 0;
        esp_err_t errRead = ESP_OK;
        while ((errRead = adc_continuous_read(adcSampler, u8Buffer, sizeof(u8Buffer), &u32Bytes, 0)) == ESP_OK) {
            const uint64_t u64Now = (uint64_t)esp_timer_get_time();
            if (u32Bytes < SOC_ADC_DIGI_RESULT_BYTES || u64Now < u64NextLog) {
                continue;
            }
            adc_digi_output_data_t adcSample;
            memcpy(&adcSample, u8Buffer + u32Bytes - SOC_ADC_DIGI_RESULT_BYTES, sizeof(adcSample));
            const int iLength = snprintf((char *)u8UartBuffer, sizeof(u8UartBuffer),
                                         "ADC raw=%u\r\n", (unsigned)adcSample.type2.data);
            ESP_ERROR_CHECK(uhci_transmit(uhciOutput, u8UartBuffer, (size_t)iLength));
            ESP_ERROR_CHECK(uhci_wait_all_tx_transaction_done(uhciOutput, 100));
            u64NextLog = u64Now + 100000;
        }
        if (errRead != ESP_ERR_TIMEOUT) {
            ESP_LOGW("ADC", "ADC reader: %s", esp_err_to_name(errRead));
        }
    }
}
