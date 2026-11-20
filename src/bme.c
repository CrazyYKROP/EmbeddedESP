#include "bme.h"
#include "bme280_reference.h"
#include "esp_check.h"
#include <string.h>

static bme280_calib_t calib;
static int32_t t_fine;
static const char *pchBmeLog = "BME280";

#include "driver/spi_master.h"
static spi_device_handle_t spiBme;

static esp_err_t bme_attach(i2c_master_bus_handle_t i2cBus)
{
    (void)i2cBus;
    const spi_bus_config_t spiBus = {
        .miso_io_num = 37, .mosi_io_num = 33, .sclk_io_num = 36,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
    };
    const spi_device_interface_config_t spiConfig = {
        .clock_speed_hz = 1000000, .mode = 0, .spics_io_num = 34, .queue_size = 1,
    };
    esp_err_t errStatus = spi_bus_initialize(SPI2_HOST, &spiBus, SPI_DMA_DISABLED);
    if (errStatus != ESP_OK) {
        return errStatus;
    }
    return spi_bus_add_device(SPI2_HOST, &spiConfig, &spiBme);
}

static esp_err_t bus_read(uint8_t u8Register, uint8_t *pu8Data, size_t zLength)
{
    uint8_t u8Tx[27] = {u8Register | 0x80};
    uint8_t u8Rx[27];
    if (zLength > sizeof(u8Tx) - 1) {
        return ESP_ERR_INVALID_SIZE;
    }
    spi_transaction_t spiTransaction = {
        .length = (zLength + 1) * 8, .tx_buffer = u8Tx, .rx_buffer = u8Rx,
    };
    esp_err_t errStatus = spi_device_polling_transmit(spiBme, &spiTransaction);
    if (errStatus == ESP_OK) {
        memcpy(pu8Data, u8Rx + 1, zLength);
    }
    return errStatus;
}

static esp_err_t bus_write(uint8_t u8Register, uint8_t u8Value)
{
    spi_transaction_t spiTransaction = {
        .flags = SPI_TRANS_USE_TXDATA, .length = 16, .tx_data = {u8Register & 0x7f, u8Value},
    };
    return spi_device_polling_transmit(spiBme, &spiTransaction);
}

static uint16_t little_u16(const uint8_t *pu8Bytes)
{
    return pu8Bytes[0] | (uint16_t)pu8Bytes[1] << 8;
}

static int16_t sign_extend_12(uint16_t u16Value)
{
    return u16Value < 2048U ? (int16_t)u16Value : (int16_t)((int32_t)u16Value - 4096);
}

esp_err_t bme_open(i2c_master_bus_handle_t i2cBus)
{
    uint8_t u8Id = 0;
    uint8_t u8Primary[26];
    uint8_t u8Humidity[7];
    ESP_RETURN_ON_ERROR(bme_attach(i2cBus), pchBmeLog, "attach sensor");
    ESP_RETURN_ON_ERROR(bus_read(0xd0, &u8Id, 1), pchBmeLog, "read sensor ID");
    if (u8Id != 0x60) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    ESP_RETURN_ON_ERROR(bus_read(0x88, u8Primary, sizeof(u8Primary)), pchBmeLog, "read primary trim");
    ESP_RETURN_ON_ERROR(bus_read(0xe1, u8Humidity, sizeof(u8Humidity)), pchBmeLog, "read humidity trim");
    calib = (bme280_calib_t){
        .dig_T1 = little_u16(u8Primary), .dig_T2 = (int16_t)little_u16(u8Primary + 2),
        .dig_T3 = (int16_t)little_u16(u8Primary + 4), .dig_P1 = little_u16(u8Primary + 6),
        .dig_P2 = (int16_t)little_u16(u8Primary + 8), .dig_P3 = (int16_t)little_u16(u8Primary + 10),
        .dig_P4 = (int16_t)little_u16(u8Primary + 12), .dig_P5 = (int16_t)little_u16(u8Primary + 14),
        .dig_P6 = (int16_t)little_u16(u8Primary + 16), .dig_P7 = (int16_t)little_u16(u8Primary + 18),
        .dig_P8 = (int16_t)little_u16(u8Primary + 20), .dig_P9 = (int16_t)little_u16(u8Primary + 22),
        .dig_H1 = u8Primary[25], .dig_H2 = (int16_t)little_u16(u8Humidity), .dig_H3 = u8Humidity[2],
        .dig_H4 = sign_extend_12((uint16_t)u8Humidity[3] << 4 | (u8Humidity[4] & 15U)),
        .dig_H5 = sign_extend_12((uint16_t)u8Humidity[5] << 4 | (u8Humidity[4] >> 4)),
        .dig_H6 = (int8_t)u8Humidity[6],
    };
    if (calib.dig_P1 == 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    ESP_RETURN_ON_ERROR(bus_write(0xf4, 0x24), pchBmeLog, "sleep mode");
    ESP_RETURN_ON_ERROR(bus_write(0xf2, 0x01), pchBmeLog, "humidity configuration");
    ESP_RETURN_ON_ERROR(bus_write(0xf5, 0x80), pchBmeLog, "500 ms standby");
    return bus_write(0xf4, 0x27);
}

// Формули компенсації з даташиту Bosch BME280
float compensate_temp(int32_t adc_T)
{
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)calib.dig_T1 << 1))) * ((int32_t)calib.dig_T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)calib.dig_T1)) * ((adc_T >> 4) - ((int32_t)calib.dig_T1))) >> 12) *
                    ((int32_t)calib.dig_T3)) >>
                   14;
    t_fine = var1 + var2;
    return ((t_fine * 5 + 128) >> 8) / 100.0f;
}

float compensate_press(int32_t adc_P)
{
    int64_t var1 = ((int64_t)t_fine) - 128000;
    int64_t var2 = var1 * var1 * (int64_t)calib.dig_P6;
    var2 = var2 + ((var1 * (int64_t)calib.dig_P5) << 17);
    var2 = var2 + (((int64_t)calib.dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)calib.dig_P3) >> 8) + ((var1 * (int64_t)calib.dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)calib.dig_P1) >> 33;
    if (var1 == 0)
        return 0.0f;
    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)calib.dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)calib.dig_P7) << 4);
    return (p / 256.0f) / 100.0f; // у гПа (hPa)
}

float compensate_hum(int32_t adc_H)
{
    int32_t v_x1 = (t_fine - ((int32_t)76800));
    v_x1 =
        (((((adc_H << 14) - (((int32_t)calib.dig_H4) << 20) - (((int32_t)calib.dig_H5) * v_x1)) + ((int32_t)16384)) >>
          15) *
         (((((((v_x1 * ((int32_t)calib.dig_H6)) >> 10) *
              (((v_x1 * ((int32_t)calib.dig_H3)) >> 11) + ((int32_t)32768))) >>
             10) +
            ((int32_t)2097152)) *
               ((int32_t)calib.dig_H2) +
           8192) >>
          14));
    v_x1 = (v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * ((int32_t)calib.dig_H1)) >> 4));
    v_x1 = (v_x1 < 0 ? 0 : v_x1);
    v_x1 = (v_x1 > 419430400 ? 419430400 : v_x1);
    return (v_x1 >> 12) / 1024.0f;
}


static uint32_t read_u20(const uint8_t *pu8Data)
{
    return (uint32_t)pu8Data[0] << 12 | (uint32_t)pu8Data[1] << 4 | pu8Data[2] >> 4;
}

esp_err_t bme_read(Weather *pWeather)
{
    uint8_t u8Data[8];
    const esp_err_t errStatus = bus_read(0xf7, u8Data, sizeof(u8Data));
    if (errStatus != ESP_OK) {
        return errStatus;
    }
    const uint32_t u32Pressure = read_u20(u8Data);
    const uint32_t u32Temperature = read_u20(u8Data + 3);
    const uint16_t u16Humidity = (uint16_t)u8Data[6] << 8 | u8Data[7];
    if (u32Pressure == 0x80000 || u32Temperature == 0x80000 || u16Humidity == 0x8000) {
        return ESP_ERR_INVALID_STATE;
    }
    pWeather->fltTemperature = compensate_temp((int32_t)u32Temperature);
    pWeather->fltPressure = compensate_press((int32_t)u32Pressure);
    pWeather->fltHumidity = compensate_hum(u16Humidity);
    return ESP_OK;
}
