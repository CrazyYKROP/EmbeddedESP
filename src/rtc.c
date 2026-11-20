#include "rtc.h"
#include "panel.h"
#include "freertos/FreeRTOS.h"

static i2c_master_dev_handle_t i2cRtc;

// Допоміжні функції конвертації BCD <-> DEC
static uint8_t dec_to_bcd(uint8_t val)
{
    return ((val / 10) << 4) | (val % 10);
}

static uint8_t bcd_to_dec(uint8_t val)
{
    return ((val >> 4) * 10) + (val & 0x0F);
}

// Запис часу в регістри 0x00..0x06
esp_err_t ds1307_set_time(i2c_master_dev_handle_t dev_handle, const ds1307_time_t *time)
{
    uint8_t write_buf[8];
    write_buf[0] = DS1307_REG_SECONDS;               // Початковий регістр
    write_buf[1] = dec_to_bcd(time->seconds) & 0x7F; // Біт 7 (CH) = 0, щоб запустити генератор
    write_buf[2] = dec_to_bcd(time->minutes);
    write_buf[3] = dec_to_bcd(time->hours) & 0x3F; // 24-годинний формат (біт 6 = 0)
    write_buf[4] = dec_to_bcd(time->day);
    write_buf[5] = dec_to_bcd(time->date);
    write_buf[6] = dec_to_bcd(time->month);
    write_buf[7] = dec_to_bcd(time->year);

    return i2c_master_transmit(dev_handle, write_buf, sizeof(write_buf), pdMS_TO_TICKS(100));
}


void rtc_open(i2c_master_bus_handle_t i2cBus)
{
    i2cRtc = i2c_add(i2cBus, DS1307_I2C_ADDR);
#ifdef SET_RTC_ON_BOOT
    const ds1307_time_t dsInitial = {
        .seconds = 0, .minutes = 0, .hours = 19, .day = 7, .date = 12, .month = 12, .year = 26,
    };
    ESP_ERROR_CHECK(ds1307_set_time(i2cRtc, &dsInitial));
#endif
}

esp_err_t rtc_read(ds1307_time_t *dsTime)
{
    const uint8_t u8Register = DS1307_REG_SECONDS;
    uint8_t u8Data[7];
    const esp_err_t errStatus = i2c_master_transmit_receive(i2cRtc, &u8Register, 1, u8Data, sizeof(u8Data), 50);
    if (errStatus != ESP_OK) {
        return errStatus;
    }
    if ((u8Data[0] & 0x80) != 0) {
        return ESP_ERR_INVALID_STATE;
    }
    dsTime->seconds = bcd_to_dec(u8Data[0] & 0x7f);
    dsTime->minutes = bcd_to_dec(u8Data[1] & 0x7f);
    if ((u8Data[2] & 0x40) != 0) {
        dsTime->hours = bcd_to_dec(u8Data[2] & 0x1f) % 12U + ((u8Data[2] & 0x20) != 0 ? 12U : 0U);
    } else {
        dsTime->hours = bcd_to_dec(u8Data[2] & 0x3f);
    }
    dsTime->day = u8Data[3] & 0x07;
    dsTime->date = bcd_to_dec(u8Data[4] & 0x3f);
    dsTime->month = bcd_to_dec(u8Data[5] & 0x1f);
    dsTime->year = bcd_to_dec(u8Data[6]);
    if (dsTime->day < 1 || dsTime->day > 7 || dsTime->month < 1 || dsTime->month > 12 ||
        dsTime->date < 1 || dsTime->date > 31 || dsTime->year > 99 ||
        dsTime->hours > 23 || dsTime->minutes > 59 || dsTime->seconds > 59) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}
