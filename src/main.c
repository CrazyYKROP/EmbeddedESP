#include <stdio.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/pulse_cnt.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "SAFE";

// ================== КОНФІГУРАЦІЯ ==================
#define PIN_LENGTH          4
#define MAX_ATTEMPTS        3
#define CORRECT_PIN         "1234"          // Заданий код

#define ENC_GPIO_A          4
#define ENC_GPIO_B          5
#define BTN_GPIO            6
#define SERVO_GPIO          7
#define BUZZER_GPIO         8

#define PCNT_UNIT           PCNT_UNIT_0
#define PCNT_H_LIM          30000
#define PCNT_L_LIM          (-30000)

// Сервопривід: 0° = замкнено, 90° = відкрито
#define SERVO_LOCKED_DUTY   410             // ~0.5ms при 50Hz, 14-bit
#define SERVO_UNLOCKED_DUTY 1229            // ~1.5ms при 50Hz, 14-bit

#define PULSES_PER_STEP 4
#define DEBOUNCE_TIME_US 200000 // 200 мс антибрязкіт кнопки

// ================== ГЛОБАЛЬНІ ЗМІННІ ==================
static QueueHandle_t btn_queue;
// ================== LEDC / СЕРВОПРИВІД ==================
static void servo_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_14_BIT,
        .freq_hz = 50,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&timer);

    ledc_channel_config_t ch = {
        .gpio_num = SERVO_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = SERVO_LOCKED_DUTY,
        .hpoint = 0,
    };
    ledc_channel_config(&ch);
}

static void servo_set_duty(uint32_t duty)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

// ================== ЗУМЕР / МЕЛОДІЯ ==================
static void buzzer_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_1,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 2000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&timer);

    ledc_channel_config_t ch = {
        .gpio_num = BUZZER_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_1,
        .timer_sel = LEDC_TIMER_1,
        .duty = 0,
        .hpoint = 0,
    };
    ledc_channel_config(&ch);
}

// Проста мелодія: послідовність {частота, тривалість_мс}, 0 = пауза
static void play_melody(const uint16_t (*notes)[2], int count)
{
    for (int i = 0; i < count; i++) {
        uint16_t freq = notes[i][0];
        uint16_t dur = notes[i][1];
        if (freq == 0) {
            ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
            ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
        } else {
            ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_1, freq);
            ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 512); // 50%
            ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
        }
        vTaskDelay(pdMS_TO_TICKS(dur));
    }
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

static const uint16_t alarm_melody[][2] = {
    {1000, 150}, {0, 50}, {1000, 150}, {0, 50}, {1000, 300}, {0, 100},
    {800, 150}, {0, 50}, {800, 150}, {0, 50}, {800, 400}
};

static const uint16_t success_melody[][2] = {
    {523, 100}, {659, 100}, {784, 100}, {1047, 300}
};

// ================== PCNT (ЕНКОДЕР) ==================
static pcnt_unit_handle_t encoder_init(void)
{
    pcnt_unit_config_t unit_config = {
        .high_limit = 32000,
        .low_limit = -32000,
    };
    pcnt_unit_handle_t pcnt_unit = NULL;
    ESP_ERROR_CHECK(pcnt_new_unit(&unit_config, &pcnt_unit));

    // Апаратний фільтр брязкоту контактів енкодера
    pcnt_glitch_filter_config_t filter_config = {
        .max_glitch_ns = 5000,
    };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(pcnt_unit, &filter_config));

    pcnt_chan_config_t chan_a_config = {
        .edge_gpio_num = ENC_GPIO_A,
        .level_gpio_num = ENC_GPIO_B,
    };
    pcnt_channel_handle_t pcnt_chan_a = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &chan_a_config, &pcnt_chan_a));

    pcnt_chan_config_t chan_b_config = {
        .edge_gpio_num = ENC_GPIO_B,
        .level_gpio_num = ENC_GPIO_A,
    };
    pcnt_channel_handle_t pcnt_chan_b = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &chan_b_config, &pcnt_chan_b));

    // Налаштування квадратурного декодування (x4)
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(pcnt_chan_a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(pcnt_chan_a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(pcnt_chan_b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(pcnt_chan_b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));

    ESP_ERROR_CHECK(pcnt_unit_enable(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_start(pcnt_unit));

    return pcnt_unit;
}

// ================== КНОПКА ==================
static void IRAM_ATTR btn_isr(void *arg)
{
    static int64_t last_press_time = 0;
    int64_t now = esp_timer_get_time();

    if (now - last_press_time > DEBOUNCE_TIME_US) {
        uint32_t gpio_num = (uint32_t)arg;
        xQueueSendFromISR(btn_queue, &gpio_num, NULL);
        last_press_time = now;
    }
}

static void button_init(void)
{
    btn_queue = xQueueCreate(10, sizeof(uint32_t));

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << BTN_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    gpio_config(&io);

    gpio_install_isr_service(0);
    gpio_isr_handler_add(BTN_GPIO, btn_isr, NULL);
}


static void register_failure(uint8_t *pu8Failures)
{
    ++*pu8Failures;
    if (*pu8Failures < MAX_ATTEMPTS) {
        printf("\nAttempt %u/%u: ", (unsigned)(*pu8Failures + 1), (unsigned)MAX_ATTEMPTS);
        return;
    }
    puts("\nLocked until reboot");
    play_melody(alarm_melody, sizeof(alarm_melody) / sizeof(alarm_melody[0]));
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

static void show_pin(const char *pchDigits)
{
    for (uint8_t u8Index = 0; u8Index < PIN_LENGTH; ++u8Index) {
        putchar('\b');
    }
    printf("%s", pchDigits);
    fflush(stdout);
}

void app_main(void)
{
    servo_init();
    buzzer_init();
    pcnt_unit_handle_t pcntEncoder = encoder_init();
    button_init();

    uint8_t u8Failures = 0;
    uint8_t u8Digit = 0;
    int8_t i8Direction = 0;
    int iPreviousDetent = 0;
    char chDigits[PIN_LENGTH + 1] = "0   ";
    printf("Attempt 1/%u: %s", (unsigned)MAX_ATTEMPTS, chDigits);
    fflush(stdout);
    for (;;) {
        uint32_t u32Button = 0;
        if (xQueueReceive(btn_queue, &u32Button, pdMS_TO_TICKS(10)) == pdTRUE) {
            register_failure(&u8Failures);
            ESP_ERROR_CHECK(pcnt_unit_clear_count(pcntEncoder));
            iPreviousDetent = 0;
            u8Digit = 0;
            i8Direction = 0;
            memcpy(chDigits, "0   ", sizeof(chDigits));
            printf("%s", chDigits);
            fflush(stdout);
            continue;
        }
        int iEdges = 0;
        ESP_ERROR_CHECK(pcnt_unit_get_count(pcntEncoder, &iEdges));
        const int iDetent = iEdges / PULSES_PER_STEP;
        int iDelta = iDetent - iPreviousDetent;
        iPreviousDetent = iDetent;
        if (iDelta > 4000) {
            iDelta -= 8000;
        } else if (iDelta < -4000) {
            iDelta += 8000;
        }
        if (iDelta == 0) {
            continue;
        }
        const int8_t i8NextDirection = iDelta > 0 ? 1 : -1;
        uint16_t u16Steps = (uint16_t)(iDelta > 0 ? iDelta : -iDelta);

        if (i8Direction != 0 && i8NextDirection != i8Direction) {
            if (++u8Digit == PIN_LENGTH) {
                if (strcmp(chDigits, CORRECT_PIN) == 0) {
                    puts("\nUnlocked");
                    servo_set_duty(SERVO_UNLOCKED_DUTY);
                    play_melody(success_melody, sizeof(success_melody) / sizeof(success_melody[0]));
                    vTaskDelay(pdMS_TO_TICKS(3000));
                    servo_set_duty(SERVO_LOCKED_DUTY);
                    u8Failures = 0;
                    printf("Attempt 1/%u: ", (unsigned)MAX_ATTEMPTS);
                } else {
                    register_failure(&u8Failures);
                }
                xQueueReset(btn_queue);
                ESP_ERROR_CHECK(pcnt_unit_clear_count(pcntEncoder));
                iPreviousDetent = 0;
                u8Digit = 0;
                i8Direction = 0;
                memcpy(chDigits, "0   ", sizeof(chDigits));
                printf("%s", chDigits);
                fflush(stdout);
                continue;
            }
            chDigits[u8Digit] = '0';
            --u16Steps;
        }

        i8Direction = i8NextDirection;
        chDigits[u8Digit] = '0' + (chDigits[u8Digit] - '0' + u16Steps) % 10U;
        show_pin(chDigits);
    }
}
