#include "ssd1306.h"
#include <memory.h>

// Відправка масиву команд (Control Byte = 0x00)
esp_err_t ssd1306_send_commands(i2c_master_dev_handle_t dev_handle, const uint8_t *cmds, size_t len)
{
    uint8_t buffer[len + 1];
    buffer[0] = 0x00; // Control byte: Co = 0, D/C# = 0 (Команди)
    memcpy(&buffer[1], cmds, len);
    return i2c_master_transmit(dev_handle, buffer, sizeof(buffer), 50);
}

// Відправка буфера пікселів (Control Byte = 0x40)
esp_err_t ssd1306_send_data(i2c_master_dev_handle_t dev_handle, const uint8_t *data, size_t len)
{
    uint8_t buffer[len + 1];
    buffer[0] = 0x40; // Control byte: Co = 0, D/C# = 1 (Дані)
    memcpy(&buffer[1], data, len);
    return i2c_master_transmit(dev_handle, buffer, sizeof(buffer), 50);
}

void ssd1306_draw_buffer(i2c_master_dev_handle_t dev_handle, const uint8_t *buffer)
{
    // Встановлюємо межі вікна запису (вся площа 128x64)
    uint8_t window_cmds[] = {
        0x00,         // Control byte: Command
        0x21, 0, 127, // Column range: 0..127
        0x22, 0, 7    // Page range: 0..7
    };
    ESP_ERROR_CHECK(i2c_master_transmit(dev_handle, window_cmds, sizeof(window_cmds), -1));

    // Формуємо пакет даних: 1 байт (0x40) + 1024 байти кадру
    uint8_t tx_buf[BUFFER_SIZE + 1];
    tx_buf[0] = 0x40; // Control byte: Data stream
    memcpy(&tx_buf[1], buffer, BUFFER_SIZE);

    ESP_ERROR_CHECK(i2c_master_transmit(dev_handle, tx_buf, sizeof(tx_buf), -1));
}

esp_err_t ssd1306_init(i2c_master_dev_handle_t dev_handle)
{
    const uint8_t init_cmds[] = {
        0xAE,       // Display OFF
        0xD5, 0x80, // Clock Divide Ratio
        0xA8, 0x3F, // Multiplex Ratio (64-1)
        0xD3, 0x00, // Display Offset
        0x40,       // Start Line 0
        0x8D, 0x14, // Charge Pump Enable
        0x20, 0x00, // Horizontal Addressing Mode
        0xA1,       // Segment Re-map
        0xC8,       // COM Output Scan Direction
        0xDA, 0x12, // COM Pins Hardware Config
        0x81, 0xCF, // Contrast
        0xD9, 0xF1, // Pre-charge Period
        0xDB, 0x40, // VCOMH Deselect Level
        0xA4,       // Entire Display ON (Resume from RAM)
        0xA6,       // Normal Display (not inverted)
        0xAF        // Display ON
    };
    
    return ssd1306_send_commands(dev_handle, init_cmds, sizeof(init_cmds));
}

// Встановлення вікна виводу (сторінка 0..7, колонка 0..127)
void ssd1306_set_cursor(i2c_master_dev_handle_t dev_handle, uint8_t page, uint8_t col)
{
    const uint8_t cmds[] = {
        0x00,                          // Control byte: команди
        0x21, col,  SSD1306_WIDTH - 1, // Column Address Range
        0x22, page, SSD1306_PAGES - 1  // Page Address Range
    };
    ESP_ERROR_CHECK(i2c_master_transmit(dev_handle, cmds, sizeof(cmds), -1));
}

// Очищення всього екрана
void ssd1306_clear(i2c_master_dev_handle_t dev_handle)
{
    uint8_t zero_line[SSD1306_WIDTH] = {0};
    for (uint8_t page = 0; page < SSD1306_PAGES; page++)
    {
        ssd1306_set_cursor(dev_handle, page, 0);
        ssd1306_send_data(dev_handle, zero_line, sizeof(zero_line));
    }

    ssd1306_set_cursor(dev_handle, 0, 0);
}
