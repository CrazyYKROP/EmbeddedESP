idf_component_register(SRCS "main.c" "button.c" "raw.c" "time.c" "state.c" "polling.c" INCLUDE_DIRS "." REQUIRES esp_driver_gpio esp_timer)
