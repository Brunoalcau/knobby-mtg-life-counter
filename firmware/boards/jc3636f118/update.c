#include "ar_hal.h"
#include "ar_hal_update.h"
#include "ar_version.h"

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include <string.h>

/* Without the signature check anyone could serve a version, so then there are
 * no updates at all. The key that must match is the one of the running app. */
#if CONFIG_SECURE_SIGNED_ON_UPDATE
#define SIGNATURES_CHECKED true
#else
#define SIGNATURES_CHECKED false
#endif

#define TASK_STACK 8192
#define TASK_PRIORITY 2
#define TIMEOUT_MS 15000
#define BUFFER_BYTES 4096  /* a server may redirect to a very long address */

static const char *TAG = "update";

/* Under the lock. */
static ar_update_status_t status;
static bool running;
static bool cancelled;

static bool available(void)
{
    return SIGNATURES_CHECKED && CONFIG_ARRUDEIA_UPDATE_URL[0] != '\0';
}

static void set_state(ar_update_state_t state)
{
    ar_hal_lock();
    status.state = state;
    ar_hal_unlock();
}

static void fail(ar_update_failure_t failure, const char *step, esp_err_t err)
{
    ESP_LOGW(TAG, "%s: %s", step, esp_err_to_name(err));
    ar_hal_lock();
    status.state = AR_UPDATE_FAILED;
    status.failure = failure;
    ar_hal_unlock();
}

static ar_update_failure_t failure_of(esp_err_t err)
{
    switch (err) {
    case ESP_ERR_OTA_VALIDATE_FAILED:
    case ESP_ERR_INVALID_VERSION:  /* another chip */
        return AR_UPDATE_FAILURE_REFUSED;
    case ESP_ERR_OTA_ROLLBACK_INVALID_STATE:  /* the running version is still on trial */
    case ESP_ERR_NO_MEM:
        return AR_UPDATE_FAILURE_OTHER;
    default:
        return AR_UPDATE_FAILURE_CONNECTION;
    }
}

static bool is_cancelled(void)
{
    ar_hal_lock();
    bool result = cancelled;
    ar_hal_unlock();
    return result;
}

static void show_progress(esp_https_ota_handle_t update)
{
    int size = esp_https_ota_get_image_size(update);
    int done = esp_https_ota_get_image_len_read(update);

    ar_hal_lock();
    status.percent = size > 0 ? (int)((int64_t)done * 100 / size) : 0;
    ar_hal_unlock();
}

/* True if the offered version is for this device and newer. Otherwise the
 * state already says why not. */
static bool accept_offer(esp_https_ota_handle_t update)
{
    const esp_app_desc_t *ours = esp_app_get_description();
    esp_app_desc_t offered;
    esp_err_t err = esp_https_ota_get_img_desc(update, &offered);

    if (err != ESP_OK) {
        fail(AR_UPDATE_FAILURE_REFUSED, "description", err);
        return false;
    }
    if (strncmp(offered.project_name, ours->project_name, sizeof(offered.project_name)) != 0) {
        fail(AR_UPDATE_FAILURE_REFUSED, "another product", ESP_ERR_NOT_SUPPORTED);
        return false;
    }
    offered.version[sizeof(offered.version) - 1] = '\0';
    if (!ar_version_newer(offered.version, ours->version)) {
        set_state(AR_UPDATE_NONE);
        return false;
    }
    ar_hal_lock();
    strlcpy(status.version, offered.version, sizeof(status.version));
    ar_hal_unlock();
    return true;
}

/* Always ends the update. */
static void download(esp_https_ota_handle_t update)
{
    esp_err_t err;

    while ((err = esp_https_ota_perform(update)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS && !is_cancelled()) {
        show_progress(update);
    }
    if (err == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        esp_https_ota_abort(update);
        set_state(AR_UPDATE_AVAILABLE);
        return;
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(update)) {
        esp_https_ota_abort(update);
        fail(failure_of(err), "download", err);
        return;
    }
    /* Checks the signature, and only then chooses the new version. */
    err = esp_https_ota_finish(update);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "ready");
        set_state(AR_UPDATE_READY);
    } else {
        fail(err == ESP_ERR_OTA_VALIDATE_FAILED ? AR_UPDATE_FAILURE_REFUSED : AR_UPDATE_FAILURE_OTHER, "check", err);
    }
}

static void update_task(void *arg)
{
    const bool wants_download = arg != NULL;
    const esp_http_client_config_t server = {
        .url = CONFIG_ARRUDEIA_UPDATE_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = TIMEOUT_MS,
        .buffer_size = BUFFER_BYTES,
        .buffer_size_tx = BUFFER_BYTES,
        .keep_alive_enable = true,
    };
    const esp_https_ota_config_t config = {.http_config = &server};
    esp_https_ota_handle_t update = NULL;
    esp_err_t err = esp_https_ota_begin(&config, &update);

    if (err != ESP_OK) {
        fail(failure_of(err), "begin", err);
    } else if (!accept_offer(update)) {
        esp_https_ota_abort(update);
    } else if (wants_download) {
        download(update);
    } else {
        esp_https_ota_abort(update);
        set_state(AR_UPDATE_AVAILABLE);
    }
    ar_hal_lock();
    running = false;
    ar_hal_unlock();
    vTaskDelete(NULL);
}

static void request(ar_update_state_t state, bool wants_download)
{
    if (!available()) return;
    ar_hal_lock();
    bool refused = running || status.state == AR_UPDATE_READY;
    if (!refused) {
        running = true;
        cancelled = false;
        status.state = state;
        status.percent = 0;
    }
    ar_hal_unlock();
    if (refused) return;
    /* Core 1, away from the display. */
    if (xTaskCreatePinnedToCore(update_task, "update", TASK_STACK, wants_download ? &status : NULL,
                                TASK_PRIORITY, NULL, 1) == pdPASS) return;
    fail(AR_UPDATE_FAILURE_OTHER, "task", ESP_ERR_NO_MEM);
    ar_hal_lock();
    running = false;
    ar_hal_unlock();
}

void ar_hal_update_check(void) { request(AR_UPDATE_CHECKING, false); }
void ar_hal_update_download(void) { request(AR_UPDATE_DOWNLOADING, true); }

void ar_hal_update_cancel(void)
{
    ar_hal_lock();
    cancelled = true;
    ar_hal_unlock();
}

void ar_hal_update_status(ar_update_status_t *out)
{
    ar_hal_lock();
    *out = status;
    ar_hal_unlock();
    if (!available()) out->state = AR_UPDATE_UNAVAILABLE;
    else if (out->state == AR_UPDATE_UNAVAILABLE) out->state = AR_UPDATE_IDLE;  /* nothing asked yet */
}

void ar_hal_restart_now(void)
{
    esp_restart();
}
