#include "ukr_font5x7.h"
#include "driver/i2c_types.h"
#include <memory.h>

// Мапінг UTF-8 байтів українських літер у індекси таблиці font_ua_5x7
int get_ukr_glyph_index(uint8_t b1, uint8_t b2)
{
    if (b1 == 0xD0)
    {
        switch (b2)
        {
        case 0x90:
            return 0; // А
        case 0x91:
            return 1; // Б
        case 0x92:
            return 2; // В
        case 0x93:
            return 3; // Г
        case 0x94:
            return 5; // Д
        case 0x95:
            return 6; // Е
        case 0x84:
            return 7; // Є
        case 0x96:
            return 8; // Ж
        case 0x97:
            return 9; // З
        case 0x98:
            return 10; // И
        case 0x86:
            return 11; // І
        case 0x87:
            return 12; // Ї
        case 0x99:
            return 13; // Й
        case 0x9A:
            return 14; // К
        case 0x9B:
            return 15; // Л
        case 0x9C:
            return 16; // М
        case 0x9D:
            return 17; // Н
        case 0x9E:
            return 18; // О
        case 0x9F:
            return 19; // П
        case 0xA0:
            return 20; // Р
        case 0xA1:
            return 21; // С
        case 0xA2:
            return 22; // Т
        case 0xA3:
            return 23; // У
        case 0xA4:
            return 24; // Ф
        case 0xA5:
            return 25; // Х
        case 0xA6:
            return 26; // Ц
        case 0xA7:
            return 27; // Ч
        case 0xA8:
            return 28; // Ш
        case 0xA9:
            return 29; // Щ
        case 0xAC:
            return 30; // Ь
        case 0xAE:
            return 31; // Ю
        case 0xAF:
            return 32; // Я
        // Малі літери, що починаються з 0xD0
        case 0xB0:
            return 33; // а
        case 0xB1:
            return 34; // б
        case 0xB2:
            return 35; // в
        case 0xB3:
            return 36; // г
        case 0xB4:
            return 38; // д
        case 0xB5:
            return 39; // е
        case 0xB6:
            return 41; // ж
        case 0xB7:
            return 42; // з
        case 0xB8:
            return 43; // и
        case 0xB9:
            return 46; // й
        case 0xBA:
            return 47; // к
        case 0xBB:
            return 48; // л
        case 0xBC:
            return 49; // м
        case 0xBD:
            return 50; // н
        case 0xBE:
            return 51; // о
        case 0xBF:
            return 52; // п
        }
    }
    else if (b1 == 0xD1)
    {
        switch (b2)
        {
        case 0x94:
            return 40; // є
        case 0x96:
            return 44; // і
        case 0x97:
            return 45; // ї
        case 0x80:
            return 53; // р
        case 0x81:
            return 54; // с
        case 0x82:
            return 55; // т
        case 0x83:
            return 56; // у
        case 0x84:
            return 57; // ф
        case 0x85:
            return 58; // х
        case 0x86:
            return 59; // ц
        case 0x87:
            return 60; // ч
        case 0x88:
            return 61; // ш
        case 0x89:
            return 62; // щ
        case 0x8C:
            return 63; // ь
        case 0x8E:
            return 64; // ю
        case 0x8F:
            return 65; // я
        }
    }
    else if (b1 == 0xD2)
    {
        if (b2 == 0x90)
            return 4; // Ґ
        if (b2 == 0x91)
            return 37; // ґ
    }
    return -1;
}

// Вивід рядка UTF-8 на екран
void ssd1306_print_ukr(i2c_master_dev_handle_t dev_handle, uint8_t page, uint8_t col, const char *str)
{
    ssd1306_set_cursor(dev_handle, page, col);
    uint8_t tx_buf[7];
    tx_buf[0] = 0x40; // Control byte: дані
    tx_buf[6] = 0x00; // Міжсимвольний інтервал (1 піксель)

    const uint8_t *p = (const uint8_t *)str;
    while (*p)
    {
        const uint8_t *glyph = glyph_space;

        if (*p < 0x80)
        { // ASCII (1 байт)
            if (*p == '\'')
                glyph = glyph_apos;
            else if (*p == '!')
                glyph = glyph_excl;
            p++;
        }
        else if ((*p == 0xD0 || *p == 0xD1 || *p == 0xD2) && *(p + 1))
        { // Кирилиця UTF-8 (2 байти)
            int idx = get_ukr_glyph_index(*p, *(p + 1));
            if (idx >= 0)
                glyph = font_ua_5x7[idx];
            p += 2;
        }
        else
        {
            p++;
        }

        memcpy(&tx_buf[1], glyph, 5);
        i2c_master_transmit(dev_handle, tx_buf, sizeof(tx_buf), -1);
    }
}