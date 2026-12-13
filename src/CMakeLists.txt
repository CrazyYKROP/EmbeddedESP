idf_component_register(
    SRCS
        "main.c" "display.c" "fs_logger.c" "relay.c" "sg90.c" "uart.c"
        "../lib/ssd1306/src/ssd1306.c"
        "../lib/eng_font5x7/src/eng_font5x7.c"
        "../lib/ukr_font5x7/src/ukr_font5x7.c"
    PRIV_INCLUDE_DIRS
        "../include"
        "../lib/ssd1306/src"
        "../lib/eng_font5x7/src"
        "../lib/ukr_font5x7/src"
    PRIV_REQUIRES
        esp_adc esp_timer esp_driver_gpio esp_driver_i2c
        esp_driver_ledc esp_driver_uart spiffs esp_partition
)
