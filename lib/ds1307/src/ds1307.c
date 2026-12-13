#include "freertos/FreeRTOS.h"
#include "ds1307.h"

static i2c_master_dev_handle_t g_dev_handle = NULL;


esp_err_t ds1307_init()
{

}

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

// Читання часу з регістрів 0x00..0x06
esp_err_t ds1307_get_time(i2c_master_dev_handle_t dev_handle, ds1307_time_t *time)
{
    uint8_t reg = DS1307_REG_SECONDS;
    uint8_t data[7];

    esp_err_t err = i2c_master_transmit_receive(dev_handle, &reg, 1, data, sizeof(data), pdMS_TO_TICKS(100));
    if (err != ESP_OK)
        return err;

    time->seconds = bcd_to_dec(data[0] & 0x7F); // Маскуємо біт CH
    time->minutes = bcd_to_dec(data[1] & 0x7F);
    time->hours = bcd_to_dec(data[2] & 0x3F); // Для 24-годинного режиму
    time->day = bcd_to_dec(data[3] & 0x07);
    time->date = bcd_to_dec(data[4] & 0x3F);
    time->month = bcd_to_dec(data[5] & 0x1F);
    time->year = bcd_to_dec(data[6]);

    return ESP_OK;
}

// Збереження налаштувань будильника в NVRAM мікросхеми (регістри 0x08..0x0A)
esp_err_t ds1307_save_alarm_to_nvram(i2c_master_dev_handle_t dev_handle, const soft_alarm_t *alarm)
{
    uint8_t buf[4] = {DS1307_REG_RAM_ALARM, alarm->hours, alarm->minutes, alarm->enabled ? 1 : 0};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf), pdMS_TO_TICKS(100));
}

// Зчитування будильника з NVRAM після перезавантаження
esp_err_t ds1307_load_alarm_from_nvram(i2c_master_dev_handle_t dev_handle, soft_alarm_t *alarm)
{
    uint8_t reg = DS1307_REG_RAM_ALARM;
    uint8_t data[3];
    esp_err_t err = i2c_master_transmit_receive(dev_handle, &reg, 1, data, sizeof(data), pdMS_TO_TICKS(100));
    if (err == ESP_OK)
    {
        alarm->hours = data[0];
        alarm->minutes = data[1];
        alarm->enabled = (data[2] == 1);
        alarm->triggered = false;
    }
    return err;
}
