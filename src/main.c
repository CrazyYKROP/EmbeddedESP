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

#if DEBOUNCE_MODE != 4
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
#endif

void app_main(void)
{
    const gpio_config_t gpioConfig = {
        .pin_bit_mask = 1ULL << gpioButton,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = DEBOUNCE_MODE == 4 ? GPIO_INTR_DISABLE : GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpioConfig));
#if DEBOUNCE_MODE != 4
    queueEdges = xQueueCreate(128, sizeof(uint64_t));
    if (queueEdges == NULL) {
        puts("Unable to allocate interrupt queue");
        return;
    }
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(gpioButton, button_isr, NULL));
#endif

    uint32_t u32Presses = 0;
#if DEBOUNCE_MODE <= 2
    uint64_t u64Edge = 0;
#if DEBOUNCE_MODE == 2
    uint64_t u64Previous = 0;
    bool fSeen = false;
#endif
    for (;;) {
        xQueueReceive(queueEdges, &u64Edge, portMAX_DELAY);
#if DEBOUNCE_MODE == 2
        const bool fAccept = !fSeen || u64Edge - u64Previous >= u32TimeFilterUs;
        fSeen = true;
        u64Previous = u64Edge;
        if (!fAccept) {
            continue;
        }
#endif
        printf("count=%" PRIu32 " edge_us=%" PRIu64 "\n", ++u32Presses, u64Edge);
    }
#else
    bool fCandidate = false;
    bool fPressed = false;
    uint64_t u64ChangedAt = 0;
#if DEBOUNCE_MODE == 3
    bool fEdgePending = false;
    uint64_t u64Edge;
#endif
    TickType_t xNext = xTaskGetTickCount();
    for (;;) {
#if DEBOUNCE_MODE == 3
        while (xQueueReceive(queueEdges, &u64Edge, 0) == pdTRUE) {
            fEdgePending = true;
        }
#endif
        const bool fLevel = gpio_get_level(gpioButton) == 0;
        const uint64_t u64Now = (uint64_t)esp_timer_get_time();
        if (fLevel != fCandidate) {
            fCandidate = fLevel;
            u64ChangedAt = u64Now;
        }
        if (fCandidate != fPressed && u64Now - u64ChangedAt >= u32StableUs) {
            fPressed = fCandidate;
#if DEBOUNCE_MODE == 3
            if (fPressed && fEdgePending) {
#else
            if (fPressed) {
#endif
                printf("count=%" PRIu32 " stable_us=%" PRIu64 "\n", ++u32Presses, u64Now);
            }
#if DEBOUNCE_MODE == 3
            fEdgePending = false;
#endif
        }
        vTaskDelayUntil(&xNext, pdMS_TO_TICKS(u32PollMs));
    }
#endif
}
