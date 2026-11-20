idf_component_register(SRCS "main.c" "panel.c" "ssd1306.c" "rtc.c" "bme.c" INCLUDE_DIRS "." REQUIRES esp_driver_i2c esp_timer esp_driver_spi)
