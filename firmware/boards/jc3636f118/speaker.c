#include "board_internal.h"
#include "pins.h"

#include "ar_hal_devices.h"

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <math.h>
#include <string.h>

/* Plain tones. The amplifier is on only while something plays. */
#define RATE_HZ 48000
#define BLOCK_FRAMES 240       /* 5 ms */
#define FADE_FRAMES 240        /* avoids a click at each end */
#define SILENCE_BLOCKS 8       /* pushes the last tone out of the buffers */
#define AMPLITUDE_MAX 26000.0f /* below full scale: the speaker is small */
#define WAITING_MAX 8
#define DURATION_MAX_MS 2000
#define TASK_STACK 4096
#define TASK_PRIORITY 4
#define WRITE_TIMEOUT_MS 200

typedef struct {
    int frequency_hz;
    int duration_ms;
} tone_t;

static const char *TAG = "speaker";

static i2s_chan_handle_t channel;
static QueueHandle_t waiting;
static volatile uint8_t volume;
static int16_t block[BLOCK_FRAMES * 2];

static bool write_block(void)
{
    size_t written;
    return i2s_channel_write(channel, block, sizeof(block), &written, WRITE_TIMEOUT_MS) == ESP_OK;
}

static bool play(const tone_t *tone)
{
    int frames = RATE_HZ / 1000 * tone->duration_ms;
    float amplitude = AMPLITUDE_MAX * (float)volume / 100.0f;
    float step = 2.0f * (float)M_PI * (float)tone->frequency_hz / RATE_HZ;
    float phase = 0;

    for (int done = 0; done < frames; done += BLOCK_FRAMES) {
        for (int i = 0; i < BLOCK_FRAMES; i++) {
            int from_edge = done + i < frames - 1 - done - i ? done + i : frames - 1 - done - i;
            float fade = from_edge <= 0 ? 0 : from_edge < FADE_FRAMES ? (float)from_edge / FADE_FRAMES : 1;
            int16_t sample = (int16_t)(sinf(phase) * amplitude * fade);
            block[i * 2] = sample;
            block[i * 2 + 1] = sample;
            phase += step;
            if (phase > 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
        }
        if (!write_block()) return false;
    }
    return true;
}

static void play_all(tone_t tone)
{
    esp_err_t err = i2s_channel_enable(channel);
    bool ok = err == ESP_OK;

    if (ok) {
        gpio_set_level(PIN_SPEAKER_AMPLIFIER, 1);
        do ok = play(&tone); while (ok && xQueueReceive(waiting, &tone, 0) == pdTRUE);
        memset(block, 0, sizeof(block));
        for (int i = 0; ok && i < SILENCE_BLOCKS; i++) ok = write_block();
        gpio_set_level(PIN_SPEAKER_AMPLIFIER, 0);
        i2s_channel_disable(channel);
    }
    if (!ok) ESP_LOGE(TAG, "sound not played");
    board_part_started(AR_PART_SPEAKER, ok);
}

static void speaker_task(void *arg)
{
    tone_t tone;
    (void)arg;
    for (;;) {
        if (xQueueReceive(waiting, &tone, portMAX_DELAY) == pdTRUE) play_all(tone);
    }
}

static esp_err_t start(void)
{
    const gpio_config_t amplifier = {
        .pin_bit_mask = 1ULL << PIN_SPEAKER_AMPLIFIER,
        .mode = GPIO_MODE_OUTPUT,
    };
    const i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    const i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_SPEAKER_BIT_CLOCK,
            .ws = PIN_SPEAKER_WORD_SELECT,
            .dout = PIN_SPEAKER_DATA,
            .din = I2S_GPIO_UNUSED,
        },
    };

    gpio_set_level(PIN_SPEAKER_AMPLIFIER, 0);
    ESP_RETURN_ON_ERROR(gpio_config(&amplifier), TAG, "amplifier");
    ESP_RETURN_ON_ERROR(i2s_new_channel(&channel_config, &channel, NULL), TAG, "channel");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(channel, &config), TAG, "mode");
    waiting = xQueueCreate(WAITING_MAX, sizeof(tone_t));
    if (waiting == NULL) return ESP_ERR_NO_MEM;
    if (xTaskCreatePinnedToCore(speaker_task, "speaker", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) == pdPASS) return ESP_OK;
    vQueueDelete(waiting);
    waiting = NULL;
    return ESP_ERR_NO_MEM;
}

bool speaker_start(void)
{
    esp_err_t err = start();
    if (err != ESP_OK) ESP_LOGE(TAG, "speaker unavailable: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

void ar_hal_sound_volume(uint8_t percent)
{
    volume = percent > 100 ? 100 : percent;
}

void ar_hal_sound(int frequency_hz, int duration_ms)
{
    const tone_t tone = {frequency_hz, duration_ms > DURATION_MAX_MS ? DURATION_MAX_MS : duration_ms};

    if (waiting == NULL || volume == 0 || duration_ms <= 0) return;
    if (frequency_hz < 50 || frequency_hz > 12000) return;
    xQueueSend(waiting, &tone, 0);
}
