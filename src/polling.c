#include "button.h"

void run_polling(void)
{
    init_button(false);
    uint32_t u32Presses = 0;
    bool fCandidate = false;
    bool fPressed = false;
    uint64_t u64ChangedAt = 0;
    TickType_t xNext = xTaskGetTickCount();
    for (;;) {
        const bool fLevel = gpio_get_level(gpioButton) == 0;
        const uint64_t u64Now = (uint64_t)esp_timer_get_time();
        if (fLevel != fCandidate) {
            fCandidate = fLevel;
            u64ChangedAt = u64Now;
        }
        if (fCandidate != fPressed && u64Now - u64ChangedAt >= u32StableUs) {
            fPressed = fCandidate;
            if (fPressed) {
                printf("count=%" PRIu32 " stable_us=%" PRIu64 "\n", ++u32Presses, u64Now);
            }
        }
        vTaskDelayUntil(&xNext, pdMS_TO_TICKS(u32PollMs));
    }
}
