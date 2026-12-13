#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "eng_font5x7.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "relay.h"
#include "sg90.h"
#include "ssd1306.h"
#include "uart.h"
#include <stdio.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

// Налаштування GPIO
#define RELAY_GPIO GPIO_NUM_4
#define PWM_GPIO GPIO_NUM_5

// Налаштування I2C
#define I2C_MASTER_NUM I2C_NUM_0
#define I2C_SDA_GPIO GPIO_NUM_8
#define I2C_SCL_GPIO GPIO_NUM_9

// Налаштування ADC
#define ADC_CHANNEL ADC_CHANNEL_0 // GPIO 1 на ESP32-S3

// Налаштування UART
#define UART_PORT_NUM UART_NUM_1 // Використовуємо UART1, щоб не заважати логам на UART0
#define UART_TX_PIN 17
#define UART_RX_PIN 18
#define UART_BAUD_RATE 115200 // Висока швидкість для потоку ADC
#define UART_BUF_SIZE 1024

// Адреси I2C
#define BME280_ADDR 0x76 // Якщо не знайдено, змініть на 0x77
#define DS1307_ADDR 0x68
#define OLED_ADDR 0x3C
#define OLED_TEXT_COLS (SSD1306_WIDTH / 6)
#define OLED_LOG_ROWS (SSD1306_PAGES - 1)
#define INPUT_CAPACITY 128
#define UART_INPUT_COLS 77

static const char *TAG = "LOGGER";

// Стан системи
typedef struct
{
    float temp_threshold;
    int light_threshold;
    bool manual_override;
    bool manual_relay_state;
    int manual_pwm_percent;
} system_config_t;

static system_config_t sys_cfg = {.temp_threshold = 28.0f,
                                  .light_threshold = 2000,
                                  .manual_override = true,
                                  .manual_relay_state = false,
                                  .manual_pwm_percent = 0};

static SemaphoreHandle_t g_cfg_mutex;
static QueueHandle_t g_sensor_trigger_queue;
static adc_oneshot_unit_handle_t g_adc1_handle;
static i2c_master_bus_handle_t g_i2c_bus_handle;

static SemaphoreHandle_t g_console_mutex;
static i2c_master_dev_handle_t g_oled;
static char g_oled_log[OLED_LOG_ROWS][OLED_TEXT_COLS + 1];
static char g_input[INPUT_CAPACITY];
static bool g_stdin_nonblocking;

static void init_display(void)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_ADDR,
        .scl_speed_hz = 100000,
    };
    esp_err_t err = i2c_master_probe(g_i2c_bus_handle, OLED_ADDR, 50);
    if (err == ESP_OK)
    {
        err = i2c_master_bus_add_device(g_i2c_bus_handle, &config, &g_oled);
    }
    if (err == ESP_OK)
    {
        err = ssd1306_init(g_oled);
        if (err != ESP_OK)
        {
            i2c_master_bus_rm_device(g_oled);
            g_oled = NULL;
        }
    }
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "OLED unavailable: %s", esp_err_to_name(err));
    }
}

static void draw_oled_row(uint8_t row, const char *text)
{
    if (g_oled == NULL)
    {
        return;
    }

    uint8_t pixels[SSD1306_WIDTH] = {0};
    for (size_t col = 0; col < OLED_TEXT_COLS && text[col] != '\0'; ++col)
    {
        unsigned char c = text[col];
        if (c < ' ' || c > '~')
        {
            c = '?';
        }
        memcpy(&pixels[col * 6], font5x7[c - ' '], 5);
    }

    const uint8_t window[] = {0x21, 0, SSD1306_WIDTH - 1, 0x22, row, row};
    esp_err_t err = ssd1306_send_commands(g_oled, window, sizeof(window));
    if (err == ESP_OK)
    {
        err = ssd1306_send_data(g_oled, pixels, sizeof(pixels));
    }
    if (err != ESP_OK)
    {
        i2c_master_bus_rm_device(g_oled);
        g_oled = NULL;
        ESP_LOGW(TAG, "OLED write failed: %s", esp_err_to_name(err));
    }
}

static void write_terminal(const char *text)
{
    uart_write_bytes(UART_PORT_NUM, text, strlen(text));
    fputs(text, stdout);
}

static const char *input_tail(size_t width)
{
    size_t length = strlen(g_input);
    return g_input + (length > width ? length - width : 0);
}

// Called with g_console_mutex held so a log cannot interrupt a prompt redraw.
static void draw_input(void)
{
    char prompt[sizeof("\r\x1b[2K> ") + UART_INPUT_COLS];
    snprintf(prompt, sizeof(prompt), "\r\x1b[2K> %s", input_tail(UART_INPUT_COLS));
    write_terminal(prompt);

    char oled_prompt[OLED_TEXT_COLS + 1];
    snprintf(oled_prompt, sizeof(oled_prompt), "> %s", input_tail(OLED_TEXT_COLS - 2));
    draw_oled_row(OLED_LOG_ROWS, oled_prompt);
}

static void console_print(const char *format, ...)
{
    char message[256];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    xSemaphoreTake(g_console_mutex, portMAX_DELAY);
    write_terminal("\r\x1b[2K");
    const char *text = message;
    while (*text != '\0')
    {
        size_t line_length = strcspn(text, "\n");
        uart_write_bytes(UART_PORT_NUM, text, line_length);
        uart_write_bytes(UART_PORT_NUM, "\r\n", 2);
        fprintf(stdout, "%.*s\n", (int)line_length, text);

        for (size_t offset = 0; offset < line_length; offset += OLED_TEXT_COLS)
        {
            memmove(g_oled_log[0], g_oled_log[1], sizeof(g_oled_log) - sizeof(g_oled_log[0]));
            size_t count = line_length - offset;
            if (count > OLED_TEXT_COLS)
            {
                count = OLED_TEXT_COLS;
            }
            memcpy(g_oled_log[OLED_LOG_ROWS - 1], text + offset, count);
            g_oled_log[OLED_LOG_ROWS - 1][count] = '\0';
        }

        text += line_length;
        if (*text == '\n')
        {
            ++text;
        }
    }

    for (uint8_t row = 0; row < OLED_LOG_ROWS; ++row)
    {
        draw_oled_row(row, g_oled_log[row]);
    }
    draw_input();
    xSemaphoreGive(g_console_mutex);
}

static void update_input(const char *line)
{
    xSemaphoreTake(g_console_mutex, portMAX_DELAY);
    if (strcmp(g_input, line) != 0)
    {
        strcpy(g_input, line);
        draw_input();
    }
    xSemaphoreGive(g_console_mutex);
}

// --- 1. Ініціалізація RTC (Встановлення початкового часу) ---
void init_rtc_time(void)
{
    // Встановлюємо початковий час (наприклад, 2026-12-07 14:30:00)
    struct tm tm = {.tm_year = 2026 - 1900,
                    .tm_mon = 11, // Грудень (0-11)
                    .tm_mday = 1,
                    .tm_hour = 14,
                    .tm_min = 30,
                    .tm_sec = 0};
    time_t t = mktime(&tm);
    struct timeval now = {.tv_sec = t};
    settimeofday(&now, NULL);
}

void get_timestamp_str(char *buf, size_t max_len)
{
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    strftime(buf, max_len, "%Y-%m-%d %H:%M:%S", &timeinfo);
}

// --- Ініціалізація ADC ---
void init_sensors(void)
{
    // ADC (Фоторезистор / аналоговий датчик)
    adc_oneshot_unit_init_cfg_t init_config1 = {.unit_id = ADC_UNIT_1};
    adc_oneshot_new_unit(&init_config1, &g_adc1_handle);

    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12, // Діапазон до ~3.1В
    };
    adc_oneshot_config_channel(g_adc1_handle, ADC_CHANNEL, &config);
}

// Імітація зчитування I2C датчика (замініть на реальний запит до BME280/SHT31)
float read_i2c_temperature(void)
{
    // Приклад: i2c_master_transmit_receive(...)
    return 24.5f + (rand() % 60) / 10.0f; // Генерує 24.5 .. 30.4 °C для тесту
}

// --- Колбек періодичного таймера (неблокуючий) ---
void periodic_timer_callback(void *arg)
{
    uint8_t dummy = 1;
    xQueueSendFromISR(g_sensor_trigger_queue, &dummy, NULL);
}

// --- Задача опитування датчиків та логіки керування ---
void sensor_task(void *pvParameters)
{
    uint8_t trigger;
    char time_str[32];

    while (1)
    {
        // Чекаємо сигналу від таймера без навантаження на CPU
        if (xQueueReceive(g_sensor_trigger_queue, &trigger, portMAX_DELAY))
        {
            int raw_light = 0;
            adc_oneshot_read(g_adc1_handle, ADC_CHANNEL, &raw_light);
            float temp = read_i2c_temperature();

            xSemaphoreTake(g_cfg_mutex, portMAX_DELAY);
            bool relay_out = false;
            int pwm_out = 0;

            if (sys_cfg.manual_override)
            {
                relay_out = sys_cfg.manual_relay_state;
                pwm_out = sys_cfg.manual_pwm_percent;
            }
            else
            {
                // Автоматичний режим за порогами
                relay_out = (temp >= sys_cfg.temp_threshold);
                pwm_out = (raw_light < sys_cfg.light_threshold) ? 80 : 0; // Якщо темно -> 80% потужності
            }
            bool is_manual = sys_cfg.manual_override;
            xSemaphoreGive(g_cfg_mutex);

            // Застосовуємо стани до периферії
            relay_switch(RELAY_GPIO, relay_out ? 1 : 0);
            sg90_set_pwm_percent(pwm_out);

            // Вивід у термінал з міткою часу RTC
            get_timestamp_str(time_str, sizeof(time_str));
            console_print("%s\nTEMP %.1f C | ADC %d\nMODE %s | RELAY %s\nPWM %d%%",
                          time_str, temp, raw_light, is_manual ? "MANUAL" : "AUTO",
                          relay_out ? "ON" : "OFF", pwm_out);
        }
    }
}

static void run_command(const char *line)
{
    char response[INPUT_CAPACITY + 32];

    xSemaphoreTake(g_cfg_mutex, portMAX_DELAY);
    if (strncmp(line, "SET TEMP ", 9) == 0)
    {
        sys_cfg.temp_threshold = strtof(line + 9, NULL);
        snprintf(response, sizeof(response), "OK: TEMP %.1f C", sys_cfg.temp_threshold);
    }
    else if (strncmp(line, "SET LIGHT ", 10) == 0)
    {
        sys_cfg.light_threshold = atoi(line + 10);
        snprintf(response, sizeof(response), "OK: LIGHT %d", sys_cfg.light_threshold);
    }
    else if (strcmp(line, "RELAY ON") == 0 || strcmp(line, "RELAY OFF") == 0)
    {
        sys_cfg.manual_override = true;
        sys_cfg.manual_relay_state = strcmp(line, "RELAY ON") == 0;
        snprintf(response, sizeof(response), "OK: RELAY %s\nMODE MANUAL", sys_cfg.manual_relay_state ? "ON" : "OFF");
    }
    else if (strncmp(line, "PWM ", 4) == 0)
    {
        sys_cfg.manual_override = true;
        sys_cfg.manual_pwm_percent = atoi(line + 4);
        snprintf(response, sizeof(response), "OK: PWM %d%%\nMODE MANUAL", sys_cfg.manual_pwm_percent);
    }
    else if (strcmp(line, "MODE AUTO") == 0)
    {
        sys_cfg.manual_override = false;
        snprintf(response, sizeof(response), "OK: MODE AUTO");
    }
    else
    {
        snprintf(response, sizeof(response), "ERR: Unknown command '%s'", line);
    }
    xSemaphoreGive(g_cfg_mutex);
    console_print("%s", response);
}

typedef struct
{
    char line[INPUT_CAPACITY];
    size_t length;
    size_t overflow;
} console_input_t;

static void receive_input(console_input_t *input, const uint8_t *bytes, int count)
{
    bool changed = false;
    for (int i = 0; i < count; ++i)
    {
        uint8_t c = bytes[i];
        if (c == '\r' || c == '\n')
        {
            if (input->length != 0)
            {
                update_input("");
                if (input->overflow == 0)
                {
                    run_command(input->line);
                }
                else
                {
                    console_print("ERR: Input too long");
                }
                input->length = 0;
                input->overflow = 0;
                input->line[0] = '\0';
                changed = false;
            }
        }
        else if (c == '\b' || c == 0x7F)
        {
            if (input->overflow != 0)
            {
                --input->overflow;
            }
            else if (input->length != 0)
            {
                input->line[--input->length] = '\0';
                changed = true;
            }
        }
        else if (c >= ' ' && c <= '~')
        {
            if (input->length < sizeof(input->line) - 1)
            {
                input->line[input->length++] = (char)c;
                input->line[input->length] = '\0';
                changed = true;
            }
            else
            {
                ++input->overflow;
            }
        }
    }

    if (changed)
    {
        update_input(input->line);
    }
}

void console_task(void *pvParameters)
{
    console_input_t uart_input = {0};
    console_input_t stdin_input = {0};
    uint8_t bytes[128];

    console_print("Commands:\nSET TEMP <value>\nSET LIGHT <0-4095>\nRELAY <ON|OFF>\nPWM <0-100>\nMODE AUTO");

    while (1)
    {
        int count = uart_read_bytes(UART_PORT_NUM, bytes, sizeof(bytes), pdMS_TO_TICKS(20));
        receive_input(&uart_input, bytes, count);
        if (g_stdin_nonblocking)
        {
            count = read(STDIN_FILENO, bytes, sizeof(bytes));
            receive_input(&stdin_input, bytes, count);
        }
    }
}

esp_err_t init_i2c(gpio_num_t gpio_sda, gpio_num_t gpio_scl)
{
    // Налаштування шини I2C
    i2c_master_bus_config_t bus_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_MASTER_NUM,
        .scl_io_num = gpio_scl,
        .sda_io_num = gpio_sda,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    return i2c_new_master_bus(&bus_config, &g_i2c_bus_handle);
}

void app_main(void)
{
    // 1. Вимикаємо буферизацію для миттєвого виводу printf
    setvbuf(stdout, NULL, _IONBF, 0);

    // 2. Переводимо stdin у неблокуючий режим (важливо для FreeRTOS!)
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    g_stdin_nonblocking = flags >= 0 && fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) == 0;

    g_cfg_mutex = xSemaphoreCreateMutex();
    g_console_mutex = xSemaphoreCreateMutex();

    if (g_cfg_mutex == NULL || g_console_mutex == NULL)
    {
        ESP_LOGE(TAG, "Failed to allocate mutexes");
        return;
    }

    g_sensor_trigger_queue = xQueueCreate(5, sizeof(uint8_t));

    if (g_sensor_trigger_queue == NULL)
    {
        ESP_LOGE(TAG, "Error with g_sensor_trigger_queue!");
        return;
    }

    // i2c
    ESP_ERROR_CHECK(init_i2c(I2C_SDA_GPIO, I2C_SCL_GPIO));

    // uart1
    ESP_ERROR_CHECK(
        init_uart_8N1(UART_PORT_NUM, UART_BAUD_RATE, UART_RX_PIN, UART_TX_PIN, UART_BUF_SIZE, 0, 0, NULL, 0));

    init_display();
    init_rtc_time();

    ESP_ERROR_CHECK(
        sg90_init(PWM_GPIO, SERVO_MODE, SERVO_TIMER, SERVO_DUTY_RES, SERVO_FREQ_HZ, LEDC_AUTO_CLK, SERVO_CHANNEL));

    relay_init(RELAY_GPIO, 0);

    init_sensors();

    // Створення паралельних задач
    xTaskCreate(sensor_task, "sensor_task", 6144, NULL, 5, NULL);
    xTaskCreate(console_task, "console_task", 6144, NULL, 4, NULL);

    // Налаштування апаратного таймера на 2 секунди (2 000 000 мкс)
    const esp_timer_create_args_t timer_args = {.callback = &periodic_timer_callback, .name = "sensor_poll_timer"};
    esp_timer_handle_t periodic_timer;
    esp_timer_create(&timer_args, &periodic_timer);
    esp_timer_start_periodic(periodic_timer, 2000000);
}
