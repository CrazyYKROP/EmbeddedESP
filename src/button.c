#include "button.h"

static QueueHandle_t queueEdges;

static void button_isr(void *pContext)
{
    (void)pContext;
    const uint64_t u64Edge = (uint64_t)esp_timer_get_time();
    BaseType_t xWoken = pdFALSE;
    if (xQueueSendFromISR(queueEdges, &u64Edge, &xWoken) == pdTRUE && xWoken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

QueueHandle_t init_button(bool fInterrupt)
{
    const gpio_config_t gpioConfig = {
        .pin_bit_mask = 1ULL << gpioButton,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = !fInterrupt ? GPIO_INTR_DISABLE : GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpioConfig));
    if (!fInterrupt) {
        return NULL;
    }
    queueEdges = xQueueCreate(128, sizeof(uint64_t));
    if (queueEdges == NULL) {
        puts("Unable to allocate interrupt queue");
        return NULL;
    }
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(gpioButton, button_isr, NULL));
    return queueEdges;
}
