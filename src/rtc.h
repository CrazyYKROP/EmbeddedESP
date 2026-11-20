#pragma once
#include "ds1307.h"

void rtc_open(i2c_master_bus_handle_t i2cBus);
esp_err_t rtc_read(ds1307_time_t *dsTime);
