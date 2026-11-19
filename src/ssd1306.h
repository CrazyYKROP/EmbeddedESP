#ifndef __SSD1306_H__
#define __SSD1306_H__

#include <stdint.h>
#include "driver/i2c_master.h"

#define SSD1306_WIDTH  128
#define SSD1306_HEIGHT 64
#define SSD1306_PAGES  (SSD1306_HEIGHT / 8)
#define BUFFER_SIZE    (SSD1306_WIDTH * SSD1306_HEIGHT / 8) // 1024 байти

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t ssd1306_send_commands(i2c_master_dev_handle_t dev_handle, const uint8_t *cmds, size_t len);
esp_err_t ssd1306_send_data(i2c_master_dev_handle_t dev_handle, const uint8_t *data, size_t len);
void ssd1306_draw_buffer(i2c_master_dev_handle_t dev_handle, const uint8_t *buffer);
esp_err_t ssd1306_init(i2c_master_dev_handle_t dev_handle);

// Встановлення позиції курсора (сторінка 0..7, колонка 0..127)
void ssd1306_set_cursor(i2c_master_dev_handle_t dev_handle, uint8_t page, uint8_t col);
void ssd1306_clear(i2c_master_dev_handle_t dev_handle);

#ifdef __cplusplus
}
#endif

#endif // __SSD1306_H__