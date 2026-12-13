#pragma once

#include "esp_err.h"

// Initialize before starting console and sensor tasks.
esp_err_t fs_logger_init(void);

// The caller serializes messages with the console mutex.
esp_err_t fs_logger_append(const char *pcMessage);

// The console task owns a single snapshot reader.
esp_err_t fs_logger_begin_read(void);
esp_err_t fs_logger_read_next(void (*pfLine)(const char *pcLine));
void fs_logger_end_read(void);
