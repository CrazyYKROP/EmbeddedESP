#pragma once
#include "driver/i2c_master.h"

i2c_master_bus_handle_t i2c_open(void);
i2c_master_dev_handle_t i2c_add(i2c_master_bus_handle_t i2cBus, uint8_t u8Address);
esp_err_t panel_open(i2c_master_bus_handle_t i2cBus);
esp_err_t panel_line(uint8_t u8Page, const char *pchText);
