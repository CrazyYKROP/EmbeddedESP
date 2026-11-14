#include "driver/ledc.h"
#include "esp_timer.h"

typedef struct {
    uint16_t u16Hz;
    uint8_t u8Ticks;
} Note;

static const Note noteScore[] = {
    {523, 4}, {0, 1}, {587, 4}, {0, 1}, {659, 6}, {0, 2},
    {698, 4}, {0, 1}, {659, 4}, {0, 1}, {523, 8},
};

typedef struct {
    esp_timer_handle_t timerTick;
    size_t zNoteIndex;
    uint8_t u8Remaining;
} Player;

static Player playerMusic;

static void player_tick(void *pContext)
{
    Player *playerState = pContext;
    if (playerState->u8Remaining != 0 && --playerState->u8Remaining != 0) {
        return;
    }

    uint32_t u32Duty = 0;
    if (playerState->zNoteIndex == sizeof(noteScore) / sizeof(noteScore[0])) {
        ESP_ERROR_CHECK(esp_timer_stop(playerState->timerTick));
    } else {
        const Note noteCurrent = noteScore[playerState->zNoteIndex++];
        playerState->u8Remaining = noteCurrent.u8Ticks;
        if (noteCurrent.u16Hz != 0) {
            ESP_ERROR_CHECK(ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, noteCurrent.u16Hz));
            u32Duty = 512;
        }
    }
    ESP_ERROR_CHECK(ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, u32Duty, 0));
}

void app_main(void)
{
    const ledc_timer_config_t ledcTimer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 523, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t ledcChannel = {
        .gpio_num = 48, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledcTimer));
    ESP_ERROR_CHECK(ledc_channel_config(&ledcChannel));

    const esp_timer_create_args_t timerArgs = {
        .callback = player_tick, .arg = &playerMusic, .name = "buzzer",
    };
    ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &playerMusic.timerTick));
    ESP_ERROR_CHECK(esp_timer_start_periodic(playerMusic.timerTick, 50000));
}
