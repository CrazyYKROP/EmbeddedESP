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

#include "bme.h"
#include "esp_timer.h"

static void update_weather(void)
{
    update_clock();
    Weather weatherReading;
    if (bme_read(&weatherReading) != ESP_OK) {
        panel_line(4, "BME280 unavailable");
        panel_line(5, "");
        panel_line(6, "");
        puts("BME280 unavailable");
        return;
    }
    char chLine[22];
    snprintf(chLine, sizeof(chLine), "T: %.1f C", weatherReading.fltTemperature);
    panel_line(4, chLine);
    snprintf(chLine, sizeof(chLine), "RH: %.1f %%", weatherReading.fltHumidity);
    panel_line(5, chLine);
    snprintf(chLine, sizeof(chLine), "P: %.1f hPa", weatherReading.fltPressure);
    panel_line(6, chLine);
    printf("T=%.1f C RH=%.1f %% P=%.1f hPa\n",
           weatherReading.fltTemperature, weatherReading.fltHumidity, weatherReading.fltPressure);
}

static void request_update(void *pTask)
{
    xTaskNotifyGive((TaskHandle_t)pTask);
}

static void request_update(void *pTask)
{
    xTaskNotifyGive((TaskHandle_t)pTask);
}

void app_main(void)
{
    const i2c_master_bus_handle_t i2cBus = i2c_open();
    ESP_ERROR_CHECK(panel_open(i2cBus));
    rtc_open(i2cBus);
    ESP_ERROR_CHECK(bme_open(i2cBus));

    const esp_timer_create_args_t timerArgs = {
        .callback = request_update, .arg = xTaskGetCurrentTaskHandle(), .name = "weather",
    };
    esp_timer_handle_t timerRefresh;
    ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &timerRefresh));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timerRefresh, 1000000));
    for (;;) {
        update_weather();
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}
