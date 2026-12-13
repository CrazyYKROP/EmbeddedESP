#pragma once

#include "driver/i2c_master.h"
#include <stddef.h>

void display_init(i2c_master_bus_handle_t hBus);

// Hold the console mutex while appending lines and refreshing the display.
void display_append_line(const char *pcText, size_t szLineLength);
void display_draw_log(void);
void display_draw_input(const char *pcInput);
