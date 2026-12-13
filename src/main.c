#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "display.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "fs_logger.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "relay.h"
#include "sg90.h"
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
#define u8InputCapacity 128
#define u8UartInputCols 77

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

static SemaphoreHandle_t hConsoleMutex;
static char acInput[u8InputCapacity];
static bool fStdinNonblocking;
static bool fShowingLog;
static bool fReadingLog;

static void write_terminal(const char *pcText)
{
    uart_write_bytes(UART_PORT_NUM, pcText, strlen(pcText));
    fputs(pcText, stdout);
}

static const char *input_tail(size_t szWidth)
{
    size_t szLength = strlen(acInput);
    return acInput + (szLength > szWidth ? szLength - szWidth : 0);
}

// Called with hConsoleMutex held so a log cannot interrupt a prompt redraw.
static void draw_input(void)
{
    if (fShowingLog)
    {
        display_draw_input(acInput);
        return;
    }

    char acPrompt[sizeof("\r\x1b[2K> ") + u8UartInputCols];
    snprintf(acPrompt, sizeof(acPrompt), "\r\x1b[2K> %s", input_tail(u8UartInputCols));
    write_terminal(acPrompt);

    display_draw_input(acInput);
}

static void console_print(const char *pcFormat, ...)
{
    char acMessage[256];
    va_list vaArgs;
    va_start(vaArgs, pcFormat);
    vsnprintf(acMessage, sizeof(acMessage), pcFormat, vaArgs);
    va_end(vaArgs);

    xSemaphoreTake(hConsoleMutex, portMAX_DELAY);
    esp_err_t errWrite = fs_logger_append(acMessage);
    if (errWrite != ESP_OK && errWrite != ESP_ERR_INVALID_STATE)
        ESP_LOGW(TAG, "Failed to append log entry");

    if (!fShowingLog)
        write_terminal("\r\x1b[2K");
    const char *pcText = acMessage;
    while (*pcText != '\0')
    {
        size_t szLineLength = strcspn(pcText, "\n");
        if (!fShowingLog)
        {
            uart_write_bytes(UART_PORT_NUM, pcText, szLineLength);
            uart_write_bytes(UART_PORT_NUM, "\r\n", 2);
            fprintf(stdout, "%.*s\n", (int)szLineLength, pcText);
        }

        display_append_line(pcText, szLineLength);
        pcText += szLineLength;
        if (*pcText == '\n')
        {
            ++pcText;
        }
    }

    display_draw_log();
    draw_input();
    xSemaphoreGive(hConsoleMutex);
}

static void update_input(const char *pcLine)
{
    xSemaphoreTake(hConsoleMutex, portMAX_DELAY);
    if (strcmp(acInput, pcLine) != 0)
    {
        strcpy(acInput, pcLine);
        draw_input();
    }
    xSemaphoreGive(hConsoleMutex);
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

static void print_log_line(const char *pcLine)
{
    xSemaphoreTake(hConsoleMutex, portMAX_DELAY);
    write_terminal("\t");
    write_terminal(pcLine);
    write_terminal("\r\n");
    xSemaphoreGive(hConsoleMutex);
}

static void run_command(const char *pcLine)
{
    if (fShowingLog)
    {
        if (strcmp(pcLine, "EXIT") == 0)
        {
            fs_logger_end_read();
            fReadingLog = false;
            xSemaphoreTake(hConsoleMutex, portMAX_DELAY);
            fShowingLog = false;
            xSemaphoreGive(hConsoleMutex);
            console_print("> EXIT\nOK: Live output resumed");
        }
        else
        {
            write_terminal("Type EXIT to resume live output.\r\n");
        }
        return;
    }

    if (strcmp(pcLine, "SHOW LOG") == 0)
    {
        xSemaphoreTake(hConsoleMutex, portMAX_DELAY);
        fReadingLog = fs_logger_begin_read() == ESP_OK;
        fShowingLog = fReadingLog;
        if (fReadingLog)
        {
            write_terminal("\r\x1b[2K> SHOW LOG (type EXIT to resume)\r\n");
            if (fs_logger_append("> SHOW LOG") == ESP_FAIL)
                ESP_LOGW(TAG, "Failed to append log entry");
        }
        xSemaphoreGive(hConsoleMutex);
        if (!fReadingLog)
            console_print("> SHOW LOG\nERR: Cannot read log");
        return;
    }

    char acResponse[u8InputCapacity + 32];

    xSemaphoreTake(g_cfg_mutex, portMAX_DELAY);
    if (strncmp(pcLine, "SET TEMP ", 9) == 0)
    {
        sys_cfg.temp_threshold = strtof(pcLine + 9, NULL);
        snprintf(acResponse, sizeof(acResponse), "OK: TEMP %.1f C", sys_cfg.temp_threshold);
    }
    else if (strncmp(pcLine, "SET LIGHT ", 10) == 0)
    {
        sys_cfg.light_threshold = atoi(pcLine + 10);
        snprintf(acResponse, sizeof(acResponse), "OK: LIGHT %d", sys_cfg.light_threshold);
    }
    else if (strcmp(pcLine, "RELAY ON") == 0 || strcmp(pcLine, "RELAY OFF") == 0)
    {
        sys_cfg.manual_override = true;
        sys_cfg.manual_relay_state = strcmp(pcLine, "RELAY ON") == 0;
        snprintf(acResponse, sizeof(acResponse), "OK: RELAY %s\nMODE MANUAL", sys_cfg.manual_relay_state ? "ON" : "OFF");
    }
    else if (strncmp(pcLine, "PWM ", 4) == 0)
    {
        sys_cfg.manual_override = true;
        sys_cfg.manual_pwm_percent = atoi(pcLine + 4);
        snprintf(acResponse, sizeof(acResponse), "OK: PWM %d%%\nMODE MANUAL", sys_cfg.manual_pwm_percent);
    }
    else if (strcmp(pcLine, "MODE AUTO") == 0)
    {
        sys_cfg.manual_override = false;
        snprintf(acResponse, sizeof(acResponse), "OK: MODE AUTO");
    }
    else
    {
        snprintf(acResponse, sizeof(acResponse), "ERR: Unknown command");
    }
    xSemaphoreGive(g_cfg_mutex);
    console_print("> %s\n%s", pcLine, acResponse);
}

typedef struct
{
    char acLine[u8InputCapacity];
    size_t szLength;
    size_t szOverflow;
} console_input_t;

static void receive_input(console_input_t *pInput, const uint8_t *pu8Bytes, size_t szCount)
{
    bool fChanged = false;
    for (size_t szIndex = 0; szIndex < szCount; ++szIndex)
    {
        uint8_t u8Byte = pu8Bytes[szIndex];
        if (u8Byte == '\r' || u8Byte == '\n')
        {
            if (pInput->szLength != 0)
            {
                update_input("");
                if (pInput->szOverflow == 0)
                {
                    run_command(pInput->acLine);
                }
                else
                {
                    console_print("ERR: Input too long");
                }
                pInput->szLength = 0;
                pInput->szOverflow = 0;
                pInput->acLine[0] = '\0';
                fChanged = false;
            }
        }
        else if (u8Byte == '\b' || u8Byte == 0x7F)
        {
            if (pInput->szOverflow != 0)
            {
                --pInput->szOverflow;
            }
            else if (pInput->szLength != 0)
            {
                pInput->acLine[--pInput->szLength] = '\0';
                fChanged = true;
            }
        }
        else if (u8Byte >= ' ' && u8Byte <= '~')
        {
            if (pInput->szLength < sizeof(pInput->acLine) - 1)
            {
                pInput->acLine[pInput->szLength++] = (char)u8Byte;
                pInput->acLine[pInput->szLength] = '\0';
                fChanged = true;
            }
            else
            {
                ++pInput->szOverflow;
            }
        }
    }

    if (fChanged)
    {
        update_input(pInput->acLine);
    }
}

void console_task(void *pvParameters)
{
    console_input_t sUartInput = {0};
    console_input_t sStdinInput = {0};
    uint8_t au8Bytes[128];

    console_print("Commands:\nSET TEMP <value>\nSET LIGHT <0-4095>\nRELAY <ON|OFF>\nPWM <0-100>\nMODE AUTO\nSHOW LOG\nEXIT (leave log view)");

    while (1)
    {
        int iCount = uart_read_bytes(UART_PORT_NUM, au8Bytes, sizeof(au8Bytes), fReadingLog ? 0 : pdMS_TO_TICKS(20));
        if (iCount > 0)
        {
            receive_input(&sUartInput, au8Bytes, (size_t)iCount);
        }
        if (fStdinNonblocking)
        {
            iCount = read(STDIN_FILENO, au8Bytes, sizeof(au8Bytes));
            if (iCount > 0)
            {
                receive_input(&sStdinInput, au8Bytes, (size_t)iCount);
            }
        }
        // Poll both input sources between lines so EXIT can interrupt a long dump.
        if (fReadingLog)
        {
            esp_err_t errRead = fs_logger_read_next(print_log_line);
            if (errRead != ESP_OK)
            {
                fs_logger_end_read();
                fReadingLog = false;
                write_terminal(errRead == ESP_ERR_NOT_FOUND
                                   ? "End of log. Type EXIT to resume.\r\n"
                                   : "Log read failed. Type EXIT to resume.\r\n");
            }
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
    esp_err_t errStorage = fs_logger_init();
    if (errStorage != ESP_OK)
        ESP_LOGE(TAG, "Cannot mount /spiffs: %s", esp_err_to_name(errStorage));
    else
        ESP_LOGI(TAG, "Mounted /spiffs");

    // 1. Вимикаємо буферизацію для миттєвого виводу printf
    setvbuf(stdout, NULL, _IONBF, 0);

    // 2. Переводимо stdin у неблокуючий режим (важливо для FreeRTOS!)
    int iFlags = fcntl(STDIN_FILENO, F_GETFL, 0);
    fStdinNonblocking = iFlags >= 0 && fcntl(STDIN_FILENO, F_SETFL, iFlags | O_NONBLOCK) == 0;

    g_cfg_mutex = xSemaphoreCreateMutex();
    hConsoleMutex = xSemaphoreCreateMutex();

    if (g_cfg_mutex == NULL || hConsoleMutex == NULL)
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

    display_init(g_i2c_bus_handle);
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
