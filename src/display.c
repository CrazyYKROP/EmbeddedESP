#include "display.h"
#include "eng_font5x7.h"
#include "esp_log.h"
#include "ssd1306.h"
#include <stdio.h>
#include <string.h>

#define u8OledAddress 0x3C
#define u8OledTextCols (SSD1306_WIDTH / 6)
#define u8OledLogRows (SSD1306_PAGES - 1)

static i2c_master_dev_handle_t hOled;
static char acOledLog[u8OledLogRows][u8OledTextCols + 1];

void display_init(i2c_master_bus_handle_t hBus)
{
    const i2c_device_config_t cfgDevice = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = u8OledAddress,
        .scl_speed_hz = 100000,
    };
    esp_err_t errOled = i2c_master_probe(hBus, u8OledAddress, 50);
    if (errOled == ESP_OK)
    {
        errOled = i2c_master_bus_add_device(hBus, &cfgDevice, &hOled);
    }
    if (errOled == ESP_OK)
    {
        errOled = ssd1306_init(hOled);
        if (errOled != ESP_OK)
        {
            i2c_master_bus_rm_device(hOled);
            hOled = NULL;
        }
    }
    if (errOled != ESP_OK)
    {
        ESP_LOGW("LOGGER", "OLED unavailable: %s", esp_err_to_name(errOled));
    }
}

static void draw_oled_row(uint8_t u8Row, const char *pcText)
{
    if (hOled == NULL)
    {
        return;
    }

    uint8_t au8Pixels[SSD1306_WIDTH] = {0};
    for (size_t szCol = 0; szCol < u8OledTextCols && pcText[szCol] != '\0'; ++szCol)
    {
        uint8_t u8Character = (uint8_t)pcText[szCol];
        if (u8Character < ' ' || u8Character > '~')
        {
            u8Character = '?';
        }
        memcpy(&au8Pixels[szCol * 6], font5x7[u8Character - ' '], 5);
    }

    const uint8_t au8Window[] = {0x21, 0, SSD1306_WIDTH - 1, 0x22, u8Row, u8Row};
    esp_err_t errOled = ssd1306_send_commands(hOled, au8Window, sizeof(au8Window));
    if (errOled == ESP_OK)
    {
        errOled = ssd1306_send_data(hOled, au8Pixels, sizeof(au8Pixels));
    }
    if (errOled != ESP_OK)
    {
        i2c_master_bus_rm_device(hOled);
        hOled = NULL;
        ESP_LOGW("LOGGER", "OLED write failed: %s", esp_err_to_name(errOled));
    }
}

void display_append_line(const char *pcText, size_t szLineLength)
{
    for (size_t szOffset = 0; szOffset < szLineLength; szOffset += u8OledTextCols)
    {
        memmove(acOledLog[0], acOledLog[1], sizeof(acOledLog) - sizeof(acOledLog[0]));
        size_t szCount = szLineLength - szOffset;
        if (szCount > u8OledTextCols)
        {
            szCount = u8OledTextCols;
        }
        memcpy(acOledLog[u8OledLogRows - 1], pcText + szOffset, szCount);
        acOledLog[u8OledLogRows - 1][szCount] = '\0';
    }
}

void display_draw_log(void)
{
    for (uint8_t u8Row = 0; u8Row < u8OledLogRows; ++u8Row)
    {
        draw_oled_row(u8Row, acOledLog[u8Row]);
    }
}

void display_draw_input(const char *pcInput)
{
    size_t szLength = strlen(pcInput);
    if (szLength > u8OledTextCols - 2)
    {
        pcInput += szLength - (u8OledTextCols - 2);
    }
    char acOledPrompt[u8OledTextCols + 1];
    snprintf(acOledPrompt, sizeof(acOledPrompt), "> %s", pcInput);
    draw_oled_row(u8OledLogRows, acOledPrompt);
}
