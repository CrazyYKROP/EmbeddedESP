#include "panel.h"
#include "eng_font5x7.h"
#include <string.h>

static i2c_master_dev_handle_t i2cPanel;

i2c_master_bus_handle_t i2c_open(void)
{
    const i2c_master_bus_config_t i2cConfig = {
        .clk_source = I2C_CLK_SRC_DEFAULT, .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_47, .scl_io_num = GPIO_NUM_48, .glitch_ignore_cnt = 7,
    };
    i2c_master_bus_handle_t i2cBus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2cConfig, &i2cBus));
    return i2cBus;
}

i2c_master_dev_handle_t i2c_add(i2c_master_bus_handle_t i2cBus, uint8_t u8Address)
{
    const i2c_device_config_t i2cConfig = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = u8Address, .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t i2cDevice;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2cBus, &i2cConfig, &i2cDevice));
    return i2cDevice;
}

esp_err_t panel_open(i2c_master_bus_handle_t i2cBus)
{
    i2cPanel = i2c_add(i2cBus, 0x3c);
    return ssd1306_init(i2cPanel);
}

esp_err_t panel_line(uint8_t u8Page, const char *pchText)
{
    const uint8_t u8Cursor[] = {0x00, 0x21, 0, 127, 0x22, u8Page, u8Page};
    esp_err_t errStatus = i2c_master_transmit(i2cPanel, u8Cursor, sizeof(u8Cursor), 50);
    if (errStatus != ESP_OK) {
        return errStatus;
    }
    uint8_t u8Pixels[129] = {0x40};
    for (size_t zPos = 1; zPos + 5 < sizeof(u8Pixels) && *pchText != '\0'; zPos += 6) {
        const unsigned char ucGlyph = (unsigned char)*pchText++;
        const size_t zGlyph = ucGlyph >= 32 && ucGlyph <= 126 ? ucGlyph - 32 : '?' - 32;
        memcpy(u8Pixels + zPos, font5x7[zGlyph], 5);
    }
    return i2c_master_transmit(i2cPanel, u8Pixels, sizeof(u8Pixels), 50);
}
