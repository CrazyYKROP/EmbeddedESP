#include "eng_font5x7.h"
#include "driver/i2c_types.h"
#include <memory.h>

// Вивід рядка тексту на вказану сторінку (рядок 0..7) і колонку X (0..127)
void ssd1306_print_eng(i2c_master_dev_handle_t dev_handle, uint8_t page, uint8_t col, const char *str)
{
    ssd1306_set_cursor(dev_handle, page, col);
    while (*str)
    {
        char c = *str++;
        if (c < 0x20 || c > 0x7E)
        {
            c = '?'; // Заміна непідтримуваних символів
        }
        uint8_t glyph[6];
        memcpy(glyph, font5x7[c - 0x20], 5);
        glyph[5] = 0x00; // 1 піксель міжсимвольного інтервалу
        ssd1306_send_data(dev_handle, glyph, sizeof(glyph));
    }
}
