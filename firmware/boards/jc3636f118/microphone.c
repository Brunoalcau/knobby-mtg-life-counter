#include "board_internal.h"
#include "pins.h"

#include "ar_hal_devices.h"

#include "driver/i2s_pdm.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <math.h>
#include <string.h>

/* Measures how loud it is and nothing else. The driver, its clock and its
 * buffers exist only while the microphone is on. */
#define RATE_HZ 16000
#define BLOCK_FRAMES 320  /* 20 ms */
#define SKIPPED_BLOCKS 5  /* the filter settles */
#define QUIET_DB 30.0f    /* shown as 0 */
#define LOUD_DB 80.0f     /* shown as 100 */
#define TASK_STACK 4096
#define TASK_PRIORITY 3
#define READ_TIMEOUT_MS 200

static const char *TAG = "microphone";

static volatile bool wanted;
static volatile int level;
static bool running;  /* the task exists; under the lock */
static int16_t block[BLOCK_FRAMES * 2];

static esp_err_t open_channel(i2s_chan_handle_t *channel)
{
    const i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    const i2s_pdm_rx_config_t config = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(RATE_HZ),
        .slot_cfg = I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.clk = PIN_MICROPHONE_CLOCK, .din = PIN_MICROPHONE_DATA},
    };
    esp_err_t err = i2s_new_channel(&channel_config, NULL, channel);

    if (err != ESP_OK) return err;
    err = i2s_channel_init_pdm_rx_mode(*channel, &config);
    if (err == ESP_OK) err = i2s_channel_enable(*channel);
    if (err != ESP_OK) i2s_del_channel(*channel);
    return err;
}

/* Loudness of one side, without its constant part. */
static float measure(int side)
{
    float mean = 0;
    float power = 0;

    for (int i = 0; i < BLOCK_FRAMES; i++) mean += block[i * 2 + side];
    mean /= BLOCK_FRAMES;
    for (int i = 0; i < BLOCK_FRAMES; i++) {
        float value = block[i * 2 + side] - mean;
        power += value * value;
    }
    return 10.0f * log10f(power / BLOCK_FRAMES + 1.0f);
}

static esp_err_t listen(void)
{
    i2s_chan_handle_t channel;
    int skipped = 0;
    esp_err_t err = open_channel(&channel);

    if (err != ESP_OK) return err;
    ESP_LOGI(TAG, "on");
    while (wanted && err == ESP_OK) {
        size_t size;
        err = i2s_channel_read(channel, block, sizeof(block), &size, READ_TIMEOUT_MS);
        if (err != ESP_OK || skipped++ < SKIPPED_BLOCKS) continue;
        /* One microphone: only one of the two sides carries it. */
        float loudness = fmaxf(measure(0), measure(1));
        float shown = (loudness - QUIET_DB) * 100.0f / (LOUD_DB - QUIET_DB);
        level = (int)fminf(fmaxf(shown, 0), 100);
    }
    memset(block, 0, sizeof(block));
    level = 0;
    i2s_channel_disable(channel);
    i2s_del_channel(channel);
    ESP_LOGI(TAG, "off");
    return err;
}

static void microphone_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (wanted) {
            esp_err_t err = listen();
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "microphone unavailable: %s", esp_err_to_name(err));
                wanted = false;
            }
            board_part_started(AR_PART_MICROPHONE, err == ESP_OK);
        }
        ar_hal_lock();
        bool done = !wanted;
        if (done) running = false;
        ar_hal_unlock();
        if (done) vTaskDelete(NULL);
    }
}

void ar_hal_microphone(bool on)
{
    ar_hal_lock();
    bool create = on && !running;
    wanted = on;
    if (create) running = true;
    ar_hal_unlock();
    if (!create) return;

    /* A past failure must not hide the result of this attempt. */
    board_part_started(AR_PART_MICROPHONE, true);
    if (xTaskCreatePinnedToCore(microphone_task, "microphone", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) == pdPASS) return;
    wanted = false;
    running = false;
    board_part_started(AR_PART_MICROPHONE, false);
}

int ar_hal_microphone_level(void)
{
    return level;
}
