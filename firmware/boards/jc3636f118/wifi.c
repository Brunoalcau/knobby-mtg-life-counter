/* Wi-Fi station. One task owns the driver and every decision; the UI and the
 * ESP-IDF event handler only send it messages. */

#include "ar_hal_wifi.h"
#include "wifi_driver.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#include <stdlib.h>
#include <string.h>

#define TASK_STACK 6144
#define TASK_PRIORITY 4
#define QUEUE_LENGTH 12

#define ATTEMPTS 4              /* before telling the person that it failed */
#define LINK_TIMEOUT_MS 20000   /* until the network gives an address */
#define LEAVE_TIMEOUT_MS 3000
#define RETRY_FIRST_MS 2000
#define RETRY_MAX_MS 60000
#define RETRY_AFTER_SCAN_MS 15000
#define FIRST_LINK_MS 4000
#define LEND_TIMEOUT_MS 5000
#define SCAN_RECORDS 40         /* one name may come from several routers */

#define TIME_SERVER "pool.ntp.org"
#define STORE_SPACE "wifi"
#define STORE_KEY "network"
#define STORE_VERSION 1

static const char *TAG = "wifi_sta";

typedef enum {
    MSG_ENABLE,
    MSG_DISABLE,
    MSG_SCAN,
    MSG_CONNECT,
    MSG_FORGET,
    MSG_LEND,
    MSG_RETURN,
    /* From here on: what the driver says. */
    MSG_STARTED,
    MSG_SCAN_DONE,
    MSG_DOWN,    /* value: see DOWN_VALUE */
    MSG_ONLINE,  /* value: IPv4 address */
} message_type_t;

#define DOWN_VALUE(reason, rssi) ((uint32_t)(reason) | (uint32_t)(uint8_t)(rssi) << 8)
#define DOWN_REASON(value) ((value) & 0xFF)
#define DOWN_RSSI(value) ((int8_t)((value) >> 8))

typedef struct {
    message_type_t type;
    uint32_t value;
} message_t;

typedef struct {
    uint8_t version;
    char ssid[AR_WIFI_SSID_SIZE];
    char password[AR_WIFI_PASSWORD_MAX + 1];
} credentials_t;

/* ---------- shared with the UI, protected by mutex ---------- */

static SemaphoreHandle_t mutex;
static QueueHandle_t queue;
static ar_wifi_status_t status;
static ar_wifi_network_t networks[AR_WIFI_NETWORKS_MAX];
static int network_count;
static credentials_t requested;
static ar_wifi_report_t report;

/* ---------- owned by the task ---------- */

/* What to do once the current link is down. */
typedef enum { NEXT_RETRY, NEXT_LINK, NEXT_SCAN, NEXT_IDLE, NEXT_OFF } next_t;

static bool driver_ready;
static volatile bool radio_on;
static volatile bool lent;  /* a room has the radio */
static bool wanted;         /* on, as far as the person knows */
static bool started;
static bool linked;        /* connecting or connected */
static bool leaving;
static bool scan_running;
static bool online;
static bool fresh;         /* just chosen by a person, who waits for an answer */
static credentials_t target;
static next_t next;
static int attempts;
static uint32_t retry_ms = RETRY_FIRST_MS;
static int64_t due_ms;     /* link timeout or next retry; 0 is none */

static bool radio_used;    /* a link was tried since the radio started */
static bool joining;       /* waiting for the radio to start again */

static void start_link(void);

static void lock(void) { xSemaphoreTake(mutex, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(mutex); }
static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

/* The compiler may drop a memset of memory that is not read again. */
static void wipe(void *memory, size_t size)
{
    volatile uint8_t *byte = memory;
    while (size-- > 0) *byte++ = 0;
}

static void set_state(ar_wifi_state_t state)
{
    lock();
    status.state = state;
    if (state != AR_WIFI_CONNECTED) status.address[0] = '\0';
    if (state == AR_WIFI_IDLE || state == AR_WIFI_OFF) status.ssid[0] = '\0';
    unlock();
}

static void set_saved(bool saved)
{
    lock();
    status.saved = saved;
    unlock();
}

/* ---------- remembered network ---------- */

static bool load_saved(credentials_t *credentials)
{
    nvs_handle_t handle;
    size_t size = sizeof(*credentials);

    if (nvs_open(STORE_SPACE, NVS_READONLY, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_get_blob(handle, STORE_KEY, credentials, &size);
    nvs_close(handle);
    bool valid = err == ESP_OK && size == sizeof(*credentials) &&
                 credentials->version == STORE_VERSION && credentials->ssid[0] != '\0';
    if (!valid) wipe(credentials, sizeof(*credentials));
    return valid;
}

/* One blob, so a power cut cannot pair a name with another password. */
static bool save(const credentials_t *credentials)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(STORE_SPACE, NVS_READWRITE, &handle);

    if (err == ESP_OK) {
        err = nvs_set_blob(handle, STORE_KEY, credentials, sizeof(*credentials));
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "network not remembered: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

static void erase_saved(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(STORE_SPACE, NVS_READWRITE, &handle);

    if (err == ESP_OK) {
        err = nvs_erase_all(handle);
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "network not erased: %s", esp_err_to_name(err));
    else set_saved(false);
}

static bool target_from_saved(void)
{
    bool found = load_saved(&target);

    set_saved(found);
    fresh = false;
    retry_ms = RETRY_FIRST_MS;
    return found;
}

/* ---------- scan ---------- */

static bool can_join(const wifi_ap_record_t *record)
{
    if (record->ssid[0] == '\0') return false;
    switch (record->authmode) {
    case WIFI_AUTH_OPEN:
    case WIFI_AUTH_OWE:
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK:
    case WIFI_AUTH_WPA3_PSK:
    case WIFI_AUTH_WPA2_WPA3_PSK:
        return true;
    default:  /* WEP and WPA are not safe; company logins are not supported */
        return false;
    }
}

static int by_signal(const void *left, const void *right)
{
    return ((const wifi_ap_record_t *)right)->rssi - ((const wifi_ap_record_t *)left)->rssi;
}

static bool already_listed(const char *ssid)
{
    for (int i = 0; i < network_count; i++) {
        if (strcmp(networks[i].ssid, ssid) == 0) return true;
    }
    return false;
}

static void finish_scan(const wifi_ap_record_t *records, int count)
{
    lock();
    network_count = 0;
    for (int i = 0; i < count && network_count < AR_WIFI_NETWORKS_MAX; i++) {
        const char *ssid = (const char *)records[i].ssid;
        if (!can_join(&records[i]) || already_listed(ssid)) continue;
        ar_wifi_network_t *network = &networks[network_count++];
        strlcpy(network->ssid, ssid, sizeof(network->ssid));
        network->rssi = records[i].rssi;
        network->secured = records[i].authmode != WIFI_AUTH_OPEN && records[i].authmode != WIFI_AUTH_OWE;
    }
    status.scanning = false;
    unlock();
}

static void collect_scan(void)
{
    uint16_t count = SCAN_RECORDS;
    wifi_ap_record_t *records = calloc(SCAN_RECORDS, sizeof(*records));

    if (records == NULL || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
        esp_wifi_clear_ap_list();
        count = 0;
    }
    if (count > 0) qsort(records, count, sizeof(*records), by_signal);
    for (int i = 0; i < count && target.ssid[0] != '\0'; i++) {
        if (strcmp((const char *)records[i].ssid, target.ssid) != 0) continue;
        ESP_LOGI(TAG, "chosen network: channel %d, signal %d dBm, security %d, cipher %d, 11ax %d",
                 records[i].primary, records[i].rssi, records[i].authmode, records[i].pairwise_cipher,
                 records[i].phy_11ax);
    }
    finish_scan(records, count);
    free(records);
}

static void run_scan(void)
{
    /* A second request shares the scan that is already running. */
    if (!scan_running) {
        esp_err_t err = esp_wifi_scan_start(NULL, false);
        scan_running = err == ESP_OK;
        if (!scan_running) {
            ESP_LOGW(TAG, "scan refused: %s", esp_err_to_name(err));
            finish_scan(NULL, 0);
        }
    }
    /* A connection attempt would interrupt the scan, so it waits. */
    if (!linked) due_ms = target.ssid[0] != '\0' ? now_ms() + RETRY_AFTER_SCAN_MS : 0;
}

/* ---------- link ---------- */

static bool is_password_problem(uint32_t reason)
{
    return reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
           reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE;
}

static ar_wifi_failure_t kind_of(uint32_t reason)
{
    if (is_password_problem(reason)) return AR_WIFI_FAILURE_PASSWORD;
    switch (reason) {
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_DISASSOC_DUE_TO_INACTIVITY:
        return AR_WIFI_FAILURE_NO_ANSWER;
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        return AR_WIFI_FAILURE_NOT_FOUND;
    default:
        return AR_WIFI_FAILURE_OTHER;
    }
}

static void report_failure(ar_wifi_failure_t failure, int code, int rssi)
{
    lock();
    report.failure = failure;
    report.code = code;
    report.rssi = rssi;
    unlock();
}

static void stop_radio(void)
{
    esp_err_t err = esp_wifi_stop();

    if (err != ESP_OK) ESP_LOGE(TAG, "stop: %s", esp_err_to_name(err));
    radio_on = false;
    started = false;
    scan_running = false;
    wipe(&target, sizeof(target));
    finish_scan(NULL, 0);
    set_state(AR_WIFI_OFF);
}

static void link_failed(uint32_t reason)
{
    if (fresh && ++attempts < ATTEMPTS) {
        start_link();
        return;
    }
    set_state(is_password_problem(reason) ? AR_WIFI_WRONG_PASSWORD : fresh ? AR_WIFI_FAILED : AR_WIFI_RETRYING);
    fresh = false;
    due_ms = now_ms() + retry_ms;
    retry_ms = retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : retry_ms * 2;
}

static void link_is_down(uint32_t reason)
{
    next_t action = next;

    linked = false;
    leaving = false;
    online = false;
    due_ms = 0;
    next = NEXT_RETRY;
    switch (action) {
    case NEXT_RETRY:
        link_failed(reason);
        break;
    case NEXT_LINK:
        attempts = 0;
        retry_ms = RETRY_FIRST_MS * 4;  /* time to read the answer */
        start_link();
        break;
    case NEXT_SCAN:
        run_scan();
        break;
    case NEXT_IDLE:
        set_state(AR_WIFI_IDLE);
        break;
    case NEXT_OFF:
        stop_radio();
        break;
    }
}

/* The driver confirms with an event; only then does the next step run. */
static void leave(next_t action)
{
    next = action;
    if (!linked) {
        link_is_down(0);
        return;
    }
    leaving = true;
    joining = false;
    due_ms = now_ms() + LEAVE_TIMEOUT_MS;
    esp_wifi_disconnect();
}

static void link_refused(esp_err_t err)
{
    ESP_LOGE(TAG, "connect: %s", esp_err_to_name(err));
    linked = false;
    joining = false;
    due_ms = 0;
    link_failed(0);
}

static void join(void)
{
    wifi_config_t config = {0};
    bool secured = target.password[0] != '\0';

    memcpy(config.sta.ssid, target.ssid, strlen(target.ssid));
    memcpy(config.sta.password, target.password, strlen(target.password));
    /* Never send a protected network's password to an open or old one that
     * uses the same name. */
    config.sta.threshold.authmode = secured ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.sta.owe_enabled = !secured;
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;

    ESP_LOGI(TAG, "joining");
    lock();
    report.attempts++;
    unlock();
    radio_used = true;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (err == ESP_OK) err = esp_wifi_connect();
    wipe(&config, sizeof(config));
    if (err != ESP_OK) link_refused(err);
}

static void start_link(void)
{
    lock();
    memcpy(status.ssid, target.ssid, sizeof(status.ssid));
    unlock();
    set_state(AR_WIFI_CONNECTING);
    if (scan_running) {
        scan_running = false;
        esp_wifi_scan_stop();
        finish_scan(NULL, 0);
    }

    linked = true;
    due_ms = now_ms() + LINK_TIMEOUT_MS;
    if (!radio_used) {
        join();
        return;
    }
    /* After a failure the driver can stay in "connecting" and refuse every new
     * attempt, so each one gets a radio that has just started. */
    joining = true;
    esp_err_t err = esp_wifi_stop();
    if (err == ESP_OK) err = esp_wifi_start();
    if (err == ESP_OK) radio_used = false;
    if (err != ESP_OK) link_refused(err);
}

static void link_is_online(uint32_t address)
{
    esp_ip4_addr_t ip = {.addr = address};

    if (!linked || leaving) return;
    bool first = !online;
    online = true;
    due_ms = 0;
    retry_ms = RETRY_FIRST_MS;
    fresh = false;
    lock();
    esp_ip4addr_ntoa(&ip, status.address, sizeof(status.address));
    if (first) report.connections++;
    unlock();
    set_state(AR_WIFI_CONNECTED);
    int rssi = 0;
    esp_wifi_sta_get_rssi(&rssi);
    ESP_LOGI(TAG, "connected, signal %d dBm", rssi);
}

/* ---------- driver ---------- */

static void send(message_type_t type, uint32_t value)
{
    const message_t message = {type, value};
    if (xQueueSend(queue, &message, pdMS_TO_TICKS(100)) != pdTRUE) ESP_LOGE(TAG, "message %d lost", type);
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    if (id == WIFI_EVENT_STA_START) send(MSG_STARTED, 0);
    else if (id == WIFI_EVENT_SCAN_DONE) send(MSG_SCAN_DONE, 0);
    else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *down = data;
        send(MSG_DOWN, DOWN_VALUE(down->reason, down->rssi));
    }
}

static void on_address(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    (void)id;
    /* Asks the public time servers. They see the address, and nothing else. */
    esp_netif_sntp_start();
    send(MSG_ONLINE, ((ip_event_got_ip_t *)data)->ip_info.ip.addr);
}

static esp_err_t prepare_driver(void)
{
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err;

    if (driver_ready) return ESP_OK;
    /* At INFO level the driver prints the network name. */
    esp_log_level_set("wifi", ESP_LOG_WARN);

    if ((err = esp_netif_init()) != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if (esp_netif_get_handle_from_ifkey("WIFI_STA_DEF") == NULL) esp_netif_create_default_wifi_sta();
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(TIME_SERVER);
    sntp.start = false;  /* only with a network */
    sntp.wait_for_sync = false;
    err = esp_netif_sntp_init(&sntp);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    err = esp_wifi_init(&config);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    /* This file decides what is remembered, not the driver. */
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return err;
    if ((err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return err;
    err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
    if (err != ESP_OK) return err;
    err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_address, NULL);
    if (err != ESP_OK) return err;
    driver_ready = true;
    return ESP_OK;
}

static void enable(void)
{
    if (radio_on) {
        if (next == NEXT_OFF) next = target.ssid[0] != '\0' ? NEXT_LINK : NEXT_IDLE;
        return;
    }
    set_state(AR_WIFI_STARTING);
    esp_err_t err = prepare_driver();
    if (err == ESP_OK) err = esp_wifi_start();
    radio_on = err == ESP_OK;
    radio_used = false;
    if (!radio_on) {
        ESP_LOGE(TAG, "Wi-Fi did not start: %s", esp_err_to_name(err));
        set_state(AR_WIFI_UNAVAILABLE);
    }
}

/* ---------- task ---------- */

static void take_requested(void)
{
    lock();
    target = requested;
    wipe(&requested, sizeof(requested));
    unlock();
    /* Kept from now on: typing it again with a knob takes minutes. */
    set_saved(save(&target));
    fresh = true;
}

static void handle(const message_t *message)
{
    /* With this off, what the driver says is about a room. */
    if (!radio_on && message->type >= MSG_STARTED) return;
    switch (message->type) {
    case MSG_ENABLE:
        wanted = true;
        if (!lent) enable();
        break;
    case MSG_LEND:
        lent = true;
        if (radio_on) leave(NEXT_OFF);
        break;
    case MSG_RETURN:
        lent = false;
        if (wanted) enable();
        break;
    case MSG_DISABLE:
        wanted = false;
        if (radio_on) leave(NEXT_OFF);
        else set_state(AR_WIFI_OFF);
        break;
    case MSG_STARTED:
        if (joining) {
            joining = false;
            join();
        } else if (!started) {
            started = true;
            if (target_from_saved()) {
                /* The scan writes the kind of network to the log. */
                set_state(AR_WIFI_CONNECTING);
                run_scan();
                due_ms = now_ms() + FIRST_LINK_MS;
            } else {
                set_state(AR_WIFI_IDLE);
            }
        }
        break;
    case MSG_SCAN:
        if (!started) finish_scan(NULL, 0);
        else if (linked && !online) leave(NEXT_SCAN);
        else run_scan();
        break;
    case MSG_SCAN_DONE:
        if (scan_running) collect_scan();
        else esp_wifi_clear_ap_list();
        scan_running = false;
        break;
    case MSG_CONNECT:
        take_requested();
        if (started && target.ssid[0] != '\0') leave(NEXT_LINK);
        break;
    case MSG_FORGET:
        erase_saved();
        wipe(&target, sizeof(target));
        if (started) leave(NEXT_IDLE);
        break;
    case MSG_DOWN:
        if (!linked || joining) break;  /* the old link, already handled */
        if (!leaving) {
            ESP_LOGW(TAG, "link lost, reason %u, signal %d dBm",
                     (unsigned)DOWN_REASON(message->value), DOWN_RSSI(message->value));
            report_failure(kind_of(DOWN_REASON(message->value)), (int)DOWN_REASON(message->value),
                           DOWN_RSSI(message->value));
        }
        link_is_down(DOWN_REASON(message->value));
        break;
    case MSG_ONLINE:
        link_is_online(message->value);
        break;
    }
}

static void handle_due(void)
{
    due_ms = 0;
    if (!linked) start_link();
    else if (leaving) link_is_down(0);  /* the driver never confirmed */
    else {
        int rssi = 0;
        esp_wifi_sta_get_rssi(&rssi);
        ESP_LOGW(TAG, "no address in time");
        report_failure(AR_WIFI_FAILURE_NO_ADDRESS, 0, rssi);
        leave(NEXT_RETRY);
    }
}

static void wifi_task(void *arg)
{
    message_t message;
    (void)arg;

    for (;;) {
        TickType_t wait = portMAX_DELAY;
        if (due_ms != 0) {
            int64_t left = due_ms - now_ms();
            wait = left > 0 ? pdMS_TO_TICKS(left) + 1 : 0;
        }
        if (xQueueReceive(queue, &message, wait) == pdTRUE) handle(&message);
        else if (due_ms != 0 && now_ms() >= due_ms) handle_due();
    }
}

static bool start_task(void)
{
    if (queue != NULL) return true;
    if (mutex == NULL) mutex = xSemaphoreCreateMutex();
    QueueHandle_t created = xQueueCreate(QUEUE_LENGTH, sizeof(message_t));
    if (mutex == NULL || created == NULL) return false;
    queue = created;
    if (xTaskCreate(wifi_task, "wifi_sta", TASK_STACK, NULL, TASK_PRIORITY, NULL) == pdPASS) return true;
    queue = NULL;
    vQueueDelete(created);
    return false;
}

/* ---------- called by the rooms ---------- */

bool wifi_lend_radio(void)
{
    if (!start_task()) return false;
    send(MSG_LEND, 0);
    for (int waited = 0; waited < LEND_TIMEOUT_MS; waited += 20) {
        if (lent && !radio_on) {
            if (prepare_driver() == ESP_OK) return true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ESP_LOGE(TAG, "the radio was not lent");
    send(MSG_RETURN, 0);
    return false;
}

void wifi_return_radio(void)
{
    send(MSG_RETURN, 0);
}

/* ---------- called by the UI ---------- */

void ar_hal_wifi_enable(bool on)
{
    /* Without the task nothing is on, so there is nothing to turn off. */
    if (!on && queue == NULL) return;
    if (!start_task()) {
        ESP_LOGE(TAG, "no memory for the Wi-Fi task");
        status.state = AR_WIFI_UNAVAILABLE;
        return;
    }
    send(on ? MSG_ENABLE : MSG_DISABLE, 0);
}

void ar_hal_wifi_status(ar_wifi_status_t *out)
{
    if (queue == NULL) {
        *out = status;
        return;
    }
    lock();
    *out = status;
    unlock();
}

void ar_hal_wifi_report(ar_wifi_report_t *out)
{
    if (queue == NULL) {
        *out = report;
        return;
    }
    lock();
    *out = report;
    unlock();
}

void ar_hal_wifi_scan(void)
{
    if (queue == NULL) return;
    lock();
    status.scanning = true;
    unlock();
    send(MSG_SCAN, 0);
}

int ar_hal_wifi_networks(ar_wifi_network_t *out, int maximum)
{
    if (queue == NULL) return 0;
    lock();
    int count = network_count < maximum ? network_count : maximum;
    memcpy(out, networks, (size_t)count * sizeof(*out));
    unlock();
    return count;
}

void ar_hal_wifi_connect(const char *ssid, const char *password)
{
    if (queue == NULL) return;
    lock();
    requested.version = STORE_VERSION;
    strlcpy(requested.ssid, ssid, sizeof(requested.ssid));
    strlcpy(requested.password, password, sizeof(requested.password));
    memcpy(status.ssid, requested.ssid, sizeof(status.ssid));
    status.state = AR_WIFI_CONNECTING;
    status.address[0] = '\0';
    unlock();
    send(MSG_CONNECT, 0);
}

void ar_hal_wifi_forget(void)
{
    if (queue != NULL) send(MSG_FORGET, 0);
}
