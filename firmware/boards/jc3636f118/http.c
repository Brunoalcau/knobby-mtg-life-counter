#include "ar_hal_http.h"
#include "ar_hal.h"
#include "ar_hal_wifi.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <string.h>

#define TASK_STACK 8192
#define TASK_PRIORITY 3
#define TIMEOUT_MS 8000

static const char *TAG = "http";

typedef struct {
    ar_http_method_t method;
    char url[AR_HTTP_URL_MAX];
    char bearer[AR_HTTP_AUTH_MAX];
    char body[AR_HTTP_BODY_MAX];
} request_t;

static SemaphoreHandle_t mutex;
static TaskHandle_t task;
static request_t pending;
static bool have_request;
static bool discard;
static ar_http_result_t result;
static char response[AR_HTTP_RESPONSE_MAX];

static bool starts_with(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

static bool url_ok(const char *url)
{
    size_t length;

    if (url == NULL) return false;
    length = strlen(url);
    if (length == 0 || length >= AR_HTTP_URL_MAX) return false;
    return starts_with(url, "http://") || starts_with(url, "https://");
}

static void wipe(char *text, size_t size)
{
    volatile char *byte = text;
    while (size-- > 0) *byte++ = '\0';
}

static bool read_body(esp_http_client_handle_t client, char *into, size_t capacity, size_t *size)
{
    size_t used = 0;

    while (used < capacity - 1) {
        int got = esp_http_client_read(client, into + used, (int)(capacity - 1 - used));
        if (got < 0) return false;
        if (got == 0) break;
        used += (size_t)got;
    }
    into[used] = '\0';
    *size = used;
    return true;
}

static void run_request(const request_t *request)
{
    const bool https = starts_with(request->url, "https://");
    const int body_length = (int)strlen(request->body);
    esp_http_client_config_t config = {
        .url = request->url,
        .timeout_ms = TIMEOUT_MS,
        .crt_bundle_attach = https ? esp_crt_bundle_attach : NULL,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    char authorization[AR_HTTP_AUTH_MAX + 8];
    char body[AR_HTTP_RESPONSE_MAX];
    int status = 0;
    size_t size = 0;
    bool ok = false;

    body[0] = '\0';
    if (client == NULL) {
        ESP_LOGE(TAG, "client not started");
    } else {
        if (request->method == AR_HTTP_POST) {
            esp_http_client_set_method(client, HTTP_METHOD_POST);
            esp_http_client_set_header(client, "Content-Type", "application/json");
        }
        if (request->bearer[0] != '\0') {
            strcpy(authorization, "Bearer ");
            strcat(authorization, request->bearer);
            esp_http_client_set_header(client, "Authorization", authorization);
        }
        if (esp_http_client_open(client, request->method == AR_HTTP_POST ? body_length : 0) == ESP_OK) {
            bool sent = request->method != AR_HTTP_POST || body_length == 0 ||
                        esp_http_client_write(client, request->body, body_length) == body_length;
            if (sent && esp_http_client_fetch_headers(client) >= 0 &&
                read_body(client, body, sizeof(body), &size)) {
                status = esp_http_client_get_status_code(client);
                ok = status > 0;
            }
            esp_http_client_close(client);
        } else {
            ESP_LOGE(TAG, "server not reached");
        }
        esp_http_client_cleanup(client);
        wipe(authorization, sizeof(authorization));
    }

    xSemaphoreTake(mutex, portMAX_DELAY);
    if (discard) {
        result.state = AR_HTTP_IDLE;
        result.status = 0;
        result.size = 0;
        discard = false;
        wipe(response, sizeof(response));
    } else if (ok) {
        memcpy(response, body, size + 1);
        result.state = AR_HTTP_DONE;
        result.status = status;
        result.size = size;
    } else {
        result.state = AR_HTTP_FAILED;
        result.status = status;
        result.size = 0;
        wipe(response, sizeof(response));
    }
    xSemaphoreGive(mutex);
    wipe(body, sizeof(body));
}

static void http_task(void *arg)
{
    (void)arg;
    for (;;) {
        request_t request;
        bool go = false;

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(mutex, portMAX_DELAY);
        if (have_request) {
            request = pending;
            have_request = false;
            go = true;
        }
        xSemaphoreGive(mutex);
        if (!go) continue;
        run_request(&request);
        wipe(request.bearer, sizeof(request.bearer));
        wipe(request.body, sizeof(request.body));
        wipe(request.url, sizeof(request.url));
    }
}

static bool ensure_task(void)
{
    if (mutex == NULL) mutex = xSemaphoreCreateMutex();
    if (mutex == NULL) return false;
    if (task != NULL) return true;
    return xTaskCreate(http_task, "http", TASK_STACK, NULL, TASK_PRIORITY, &task) == pdPASS;
}

bool ar_hal_http_start(ar_http_method_t method, const char *url, const char *bearer, const char *body)
{
    ar_wifi_status_t wifi;
    size_t auth_length = bearer != NULL ? strlen(bearer) : 0;
    size_t body_length = body != NULL ? strlen(body) : 0;

    if (!url_ok(url) || auth_length >= AR_HTTP_AUTH_MAX || body_length >= AR_HTTP_BODY_MAX) return false;
    ar_hal_wifi_status(&wifi);
    if (wifi.state != AR_WIFI_CONNECTED) return false;
    if (!ensure_task()) return false;

    xSemaphoreTake(mutex, portMAX_DELAY);
    if (result.state == AR_HTTP_BUSY) {
        xSemaphoreGive(mutex);
        return false;
    }
    pending.method = method;
    strcpy(pending.url, url);
    strcpy(pending.bearer, bearer != NULL ? bearer : "");
    strcpy(pending.body, body != NULL ? body : "");
    have_request = true;
    result.state = AR_HTTP_BUSY;
    result.status = 0;
    result.size = 0;
    discard = false;
    wipe(response, sizeof(response));
    xSemaphoreGive(mutex);
    xTaskNotifyGive(task);
    return true;
}

void ar_hal_http_result(ar_http_result_t *out)
{
    if (mutex == NULL) {
        *out = (ar_http_result_t){.state = AR_HTTP_IDLE};
        return;
    }
    xSemaphoreTake(mutex, portMAX_DELAY);
    *out = result;
    xSemaphoreGive(mutex);
}

size_t ar_hal_http_read(void *data, size_t capacity)
{
    size_t size = 0;

    if (mutex == NULL) return 0;
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (result.state == AR_HTTP_DONE && result.size <= capacity) {
        size = result.size;
        memcpy(data, response, size);
    }
    xSemaphoreGive(mutex);
    return size;
}

void ar_hal_http_clear(void)
{
    if (mutex == NULL) return;
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (result.state == AR_HTTP_BUSY) {
        discard = true;
    } else {
        result.state = AR_HTTP_IDLE;
        result.status = 0;
        result.size = 0;
        wipe(response, sizeof(response));
    }
    xSemaphoreGive(mutex);
}
