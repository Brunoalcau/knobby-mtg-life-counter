#include "board.h"
#include "board_internal.h"
#include "pins.h"

#include "ar_hal.h"
#include "ar_hal_wifi.h"

#include "driver/ledc.h"
#include "esp_app_desc.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <sys/time.h>
#include <time.h>

#define BACKLIGHT_DUTY_MAX 1023  /* 10 bits */

static const char *TAG = "board";

static TaskHandle_t ui_task;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool store_ready;

/* Sources: docs/audit/HARDWARE_VALIDATION.md. No knob button is
 * documented for this board, so it stays absent. */
static ar_part_state_t parts[AR_PART_COUNT] = {
    [AR_PART_BLUETOOTH] = AR_PART_READY,
    [AR_PART_MICROPHONE] = AR_PART_READY,
    [AR_PART_SD_CARD] = AR_PART_READY,
};

const ar_board_info_t *ar_hal_board(void)
{
    static ar_board_info_t info = {.name = "JC3636F118"};
    info.version = esp_app_get_description()->version;
    return &info;
}

ar_part_state_t ar_hal_part(ar_part_t part)
{
    if (part != AR_PART_WIFI) return parts[part];

    /* The radio starts only when a person turns it on. */
    ar_wifi_status_t wifi;
    ar_hal_wifi_status(&wifi);
    return wifi.state == AR_WIFI_UNAVAILABLE ? AR_PART_FAILED : AR_PART_READY;
}

uint32_t ar_hal_millis(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* The chip starts counting from 1970. */
#define KNOWN_TIME 1767225600  /* 1 Jan 2026 */

int64_t ar_hal_time(void)
{
    time_t now = time(NULL);
    return now >= KNOWN_TIME ? now : 0;
}

void ar_hal_set_time(int64_t utc)
{
    const struct timeval now = {.tv_sec = (time_t)utc};
    settimeofday(&now, NULL);
}

/* With the radio off this is not good enough for secrets, only for games. */
uint32_t ar_hal_random(void)
{
    return esp_random();
}

size_t ar_hal_free_memory(void)
{
    return esp_get_free_heap_size();
}

ar_restart_t ar_hal_restart(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP:
        return AR_RESTART_CRASH;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        return AR_RESTART_FROZEN;
    case ESP_RST_BROWNOUT:
        return AR_RESTART_POWER_DROP;
    default:
        return AR_RESTART_NORMAL;
    }
}

bool ar_hal_version_on_trial(void)
{
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

void ar_hal_version_accept(void)
{
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err == ESP_OK) ESP_LOGI(TAG, "new version accepted");
    else ESP_LOGE(TAG, "new version not accepted: %s", esp_err_to_name(err));
}

ar_hal_memory_t ar_hal_internal_memory(void)
{
    return (ar_hal_memory_t){
        .free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        .lowest = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
    };
}

void ar_hal_lock(void)
{
    portENTER_CRITICAL(&lock);
}

void ar_hal_unlock(void)
{
    portEXIT_CRITICAL(&lock);
}

void ar_hal_wake_ui(void)
{
    if (ui_task != NULL) xTaskNotifyGive(ui_task);
}

/* ---------- backlight ---------- */

void backlight_start(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_USE_XTAL_CLK,
    };
    const ledc_channel_config_t channel = {
        .gpio_num = PIN_LCD_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void ar_hal_set_brightness(uint8_t percent)
{
    if (percent > 100) percent = 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent * BACKLIGHT_DUTY_MAX / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

/* ---------- storage ---------- */

void store_start(void)
{
    esp_err_t err = nvs_flash_init();

    store_ready = err == ESP_OK;
    /* Do not erase here: the partition may hold data worth recovering. */
    if (!store_ready) ESP_LOGE(TAG, "settings will not be saved: %s", esp_err_to_name(err));
    nvs_stats_t stats;
    if (store_ready && nvs_get_stats(NULL, &stats) == ESP_OK) {
        ESP_LOGI(TAG, "settings: %u of %u entries in use", (unsigned)stats.used_entries, (unsigned)stats.total_entries);
    }
}

bool ar_hal_store_read(const char *space, const char *key, int32_t *value)
{
    nvs_handle_t handle;

    if (!store_ready || nvs_open(space, NVS_READONLY, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_get_i32(handle, key, value);
    nvs_close(handle);
    return err == ESP_OK;
}

bool ar_hal_store_write(const char *space, const char *key, int32_t value)
{
    nvs_handle_t handle;

    if (!store_ready || nvs_open(space, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_i32(handle, key, value);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) ESP_LOGE(TAG, "setting not saved: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

size_t ar_hal_store_read_data(const char *space, const char *key, void *data, size_t capacity)
{
    nvs_handle_t handle;
    size_t size = capacity;

    if (!store_ready || nvs_open(space, NVS_READONLY, &handle) != ESP_OK) return 0;
    esp_err_t err = nvs_get_blob(handle, key, data, &size);
    nvs_close(handle);
    return err == ESP_OK ? size : 0;
}

bool ar_hal_store_write_data(const char *space, const char *key, const void *data, size_t size)
{
    nvs_handle_t handle;

    if (!store_ready || nvs_open(space, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(handle, key, data, size);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) ESP_LOGE(TAG, "setting not saved: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

void board_part_started(ar_part_t part, bool ok)
{
    parts[part] = ok ? AR_PART_READY : AR_PART_FAILED;
}

void board_start(void)
{
    ui_task = xTaskGetCurrentTaskHandle();
    if (ar_hal_restart() != AR_RESTART_NORMAL) ESP_LOGW(TAG, "started after a crash, reset reason %d", (int)esp_reset_reason());
    touch_hold_reset();
    backlight_start();
    store_start();
    board_part_started(AR_PART_STORAGE, store_ready);
    display_start();
    board_part_started(AR_PART_TOUCH, touch_start());
    board_part_started(AR_PART_KNOB, knob_start());
    parts[AR_PART_MOTION] = motion_start();
    parts[AR_PART_HAPTICS] = haptics_start(touch_bus());
    board_part_started(AR_PART_SPEAKER, speaker_start());
    /* Sources disagree on whether this measures the battery or the 5 V line. */
    parts[AR_PART_BATTERY] = AR_PART_LIMITED;
    if (!supply_start()) parts[AR_PART_BATTERY] = AR_PART_FAILED;
}
