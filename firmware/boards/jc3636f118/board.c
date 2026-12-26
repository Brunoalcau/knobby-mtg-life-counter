#include "board.h"
#include "board_internal.h"
#include "pins.h"

#include "ar_hal.h"

#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#define BACKLIGHT_DUTY_MAX 1023  /* 10 bits */

static const char *TAG = "board";

static TaskHandle_t ui_task;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool store_ready;

const ar_board_info_t *ar_hal_board(void)
{
    /* Battery sense exists but is not calibrated; no motor or knob button is
     * documented for this board. */
    static const ar_board_info_t info = {.name = "JC3636F118"};
    return &info;
}

uint32_t ar_hal_millis(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

size_t ar_hal_free_memory(void)
{
    return esp_get_free_heap_size();
}

bool ar_hal_crashed(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
    case ESP_RST_CPU_LOCKUP:
        return true;
    default:
        return false;
    }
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

void board_start(void)
{
    ui_task = xTaskGetCurrentTaskHandle();
    if (ar_hal_crashed()) ESP_LOGW(TAG, "started after a crash, reset reason %d", (int)esp_reset_reason());
    backlight_start();
    store_start();
    display_start();
    touch_start();
    knob_start();
}
