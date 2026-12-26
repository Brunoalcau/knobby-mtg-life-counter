#include "board_internal.h"
#include "pins.h"

#include "ar_hal_devices.h"

#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

/* The card is mounted only during a check, so it can be pulled out at any other
 * time. Nothing is ever written or formatted. */
#define MOUNT_POINT "/sdcard"
#define TASK_STACK 6144
#define TASK_PRIORITY 2

static const char *TAG = "card";

static ar_card_t card;  /* under the lock */

static void finish(ar_card_t result)
{
    ar_hal_lock();
    card = result;
    ar_hal_unlock();
}

static ar_card_t check(void)
{
    const esp_vfs_fat_mount_config_t mount = {.format_if_mount_failed = false, .max_files = 1};
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    const sdmmc_slot_config_t slot = {
        .clk = PIN_CARD_CLOCK,
        .cmd = PIN_CARD_COMMAND,
        .d0 = PIN_CARD_D0,
        .d1 = PIN_CARD_D1,
        .d2 = PIN_CARD_D2,
        .d3 = PIN_CARD_D3,
        .d4 = GPIO_NUM_NC,
        .d5 = GPIO_NUM_NC,
        .d6 = GPIO_NUM_NC,
        .d7 = GPIO_NUM_NC,
        .cd = SDMMC_SLOT_NO_CD,
        .wp = SDMMC_SLOT_NO_WP,
        .width = 4,
        .flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP,
    };
    ar_card_t result = {.state = AR_CARD_NONE};
    sdmmc_card_t *device;
    uint64_t total;
    uint64_t left;

    host.slot = SDMMC_HOST_SLOT_1;
    esp_err_t err = esp_vfs_fat_sdmmc_mount(MOUNT_POINT, &host, &slot, &mount, &device);
    /* A missing card does not answer; anything else is a card or board problem. */
    board_part_started(AR_PART_SD_CARD, err != ESP_ERR_NO_MEM && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_INVALID_ARG);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "not mounted: %s", esp_err_to_name(err));
        if (err != ESP_ERR_TIMEOUT) result.state = AR_CARD_UNREADABLE;
        return result;
    }
    result.state = AR_CARD_UNREADABLE;
    if (esp_vfs_fat_info(MOUNT_POINT, &total, &left) == ESP_OK) {
        result = (ar_card_t){AR_CARD_OK, (uint32_t)(total >> 20), (uint32_t)(left >> 20)};
    }
    esp_vfs_fat_sdcard_unmount(MOUNT_POINT, device);
    return result;
}

static void card_task(void *arg)
{
    (void)arg;
    finish(check());
    vTaskDelete(NULL);
}

void ar_hal_card_check(void)
{
    ar_hal_lock();
    bool busy = card.state == AR_CARD_CHECKING;
    card = (ar_card_t){.state = AR_CARD_CHECKING};
    ar_hal_unlock();
    if (busy) return;
    if (xTaskCreatePinnedToCore(card_task, "card", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) == pdPASS) return;
    ESP_LOGE(TAG, "no memory to check the card");
    finish((ar_card_t){.state = AR_CARD_UNKNOWN});
}

void ar_hal_card(ar_card_t *out)
{
    ar_hal_lock();
    *out = card;
    ar_hal_unlock();
}
