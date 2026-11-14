#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ldr.h"
#include "servo.h"

static uint16_t angle_from_voltage(uint16_t u16Mv)
{
    if (u16Mv < 50) {
        u16Mv = 50;
    } else if (u16Mv > 3000) {
        u16Mv = 3000;
    }
    return 10U + (uint32_t)(u16Mv - 50U) * 160U / 2950U;
}

void app_main(void)
{
    ldr_init();
    servo_init();
    TickType_t xWake = xTaskGetTickCount();
    for (;;) {
        const uint16_t u16Mv = ldr_read_mv();
        const uint16_t u16Angle = angle_from_voltage(u16Mv);
        servo_set_angle(u16Angle);
        printf("LDR %u mV | servo %u deg\n", (unsigned)u16Mv, (unsigned)u16Angle);
        vTaskDelayUntil(&xWake, pdMS_TO_TICKS(100));
    }
}
