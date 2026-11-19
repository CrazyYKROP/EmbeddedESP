#include <stdio.h>
#include "panel.h"
#include "rtc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const pchDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static void update_clock(void)
{
    ds1307_time_t dsTime;
    if (rtc_read(&dsTime) != ESP_OK) {
        panel_line(0, "RTC unavailable");
        panel_line(2, "");
        puts("RTC unavailable");
        return;
    }

    char chDate[22];
    char chTime[22];
    snprintf(chDate, sizeof(chDate), "%s %02u.%02u.%04u", pchDays[dsTime.day - 1],
             (unsigned)dsTime.date, (unsigned)dsTime.month, 2000U + dsTime.year);
    snprintf(chTime, sizeof(chTime), "%02u:%02u:%02u",
             (unsigned)dsTime.hours, (unsigned)dsTime.minutes, (unsigned)dsTime.seconds);
    panel_line(0, chDate);
    panel_line(2, chTime);
    printf("%s %s\n", chDate, chTime);
}

void app_main(void)
{
    const i2c_master_bus_handle_t i2cBus = i2c_open();
    ESP_ERROR_CHECK(panel_open(i2cBus));
    rtc_open(i2cBus);
    TickType_t xWake = xTaskGetTickCount();
    for (;;) {
        update_clock();
        vTaskDelayUntil(&xWake, pdMS_TO_TICKS(1000));
    }
}
