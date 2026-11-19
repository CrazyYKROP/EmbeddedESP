#pragma once
#include <stdint.h>
#include "driver/i2c_master.h"

#define DS1307_I2C_ADDR 0x68

// Регістри DS1307
#define DS1307_REG_SECONDS 0x00
#define DS1307_REG_RAM_ALARM 0x08 // Використаємо перший байт NVRAM для збереження будильника

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint8_t seconds;
    uint8_t minutes;
    uint8_t hours;
    uint8_t day;
    uint8_t date;
    uint8_t month;
    uint8_t year;
} ds1307_time_t;

typedef struct
{
    uint8_t hours;
    uint8_t minutes;
    bool enabled;
    bool triggered;
} soft_alarm_t;

esp_err_t ds1307_init();
esp_err_t ds1307_set_time(i2c_master_dev_handle_t dev_handle, const ds1307_time_t *time);
esp_err_t ds1307_get_time(i2c_master_dev_handle_t dev_handle, ds1307_time_t *time);
esp_err_t ds1307_save_alarm_to_nvram(i2c_master_dev_handle_t dev_handle, const soft_alarm_t *alarm);
esp_err_t ds1307_load_alarm_from_nvram(i2c_master_dev_handle_t dev_handle, soft_alarm_t *alarm);

#ifdef __cplusplus
}
#endif
