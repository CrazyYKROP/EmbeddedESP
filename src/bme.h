#pragma once
#include "driver/i2c_master.h"

typedef struct {
    float fltTemperature;
    float fltHumidity;
    float fltPressure;
} Weather;

esp_err_t bme_open(i2c_master_bus_handle_t i2cBus);
esp_err_t bme_read(Weather *pWeather);
