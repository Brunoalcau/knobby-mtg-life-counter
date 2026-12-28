/* Rooms between boards. The host opens a WPA3 network of its own whose password
 * is the code, so the Wi-Fi itself decides who gets in and hides the messages.
 * Inside it, each guest has one TCP connection to the host.
 *
 * On the wire: one byte of answer from the host, then messages after their
 * size. A size of 0 is a heartbeat. One task owns the radio and the sockets;
 * the UI only sends, and takes what arrived from a queue. */

#include "ar_hal_room.h"
#include "wifi_driver.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TASK_STACK 5120
#define TASK_PRIORITY 4
#define INBOX_LENGTH 12

#define NAME_PREFIX "Arrudeia-"
#define CHANNEL 6
#define PORT 4080
#define ANSWER_YES 'Y'
#define ANSWER_FULL 'F'

#define SCAN_ATTEMPTS 3
#define SCAN_RECORDS 30
#define ROOMS_MAX 4             /* nearby at the same time: the code tells which */
#define JOIN_ATTEMPTS 3
#define JOIN_TIMEOUT_MS 12000
#define ANSWER_TIMEOUT_MS 3000
#define RETRY_MS 500
#define WAIT_MS 200
#define HEARTBEAT_MS 1000
#define SILENCE_MS 3500
#define GOODBYE_MS 1000
#define STATION_SILENCE_S 10    /* the shortest that the driver takes */

#define BIT_ADDRESS BIT0
#define BIT_DOWN BIT1
#define BIT_STOP BIT2

typedef enum { ASK_NOTHING, ASK_OPEN, ASK_JOIN } ask_t;

typedef struct {
    uint8_t place;
    uint8_t size;
    uint16_t visit;
    uint8_t data[AR_ROOM_MESSAGE_MAX];
} letter_t;

typedef struct {
    int socket;       /* -1: none */
    uint16_t visit;   /* of who is, or was last, in this place */
    bool broken;      /* the UI could not send */
    uint32_t address;
    uint32_t heard_at;
    uint32_t said_at;
    size_t used;
    uint8_t in[2 * (AR_ROOM_MESSAGE_MAX + 1)];
} link_t;

static const char *TAG = "room";

/* ---------- shared with the UI, protected by mutex ---------- */

static SemaphoreHandle_t mutex;
static EventGroupHandle_t events;
static QueueHandle_t inbox;
static TaskHandle_t task;
static ar_room_status_t shown;
static ask_t asked;
static char asked_code[AR_ROOM_CODE_DIGITS + 1];
static volatile uint32_t session;  /* a new one each time the UI asks for something */
static uint16_t visits;
static uint16_t seen_visits;       /* the UI knows about them */
/* Of the guests; a guest uses the first one for the host. */
static link_t links[AR_ROOM_GUESTS_MAX] = {{.socket = -1}, {.socket = -1}, {.socket = -1}};

/* ---------- owned by the task ---------- */

static uint32_t current;           /* the session it works for */
static bool hosting;
static volatile int down_reason;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static void lock(void) { xSemaphoreTake(mutex, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(mutex); }
static bool wanted(void) { return session == current; }

static void set_state(ar_room_state_t state)
{
    lock();
    if (wanted()) shown.state = state;
    unlock();
    ESP_LOGI(TAG, "state %d", state);
}

static void pause_ms(uint32_t ms)
{
    xEventGroupWaitBits(events, BIT_STOP, pdFALSE, pdFALSE, pdMS_TO_TICKS(ms));
}

/* ---------- links ---------- */

static void begin_link(int place, int connection, uint32_t address)
{
    const int yes = 1;

    setsockopt(connection, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    lock();
    if (++visits == 0) visits = 1;
    links[place] = (link_t){.socket = connection, .visit = visits, .address = address, .heard_at = now_ms(), .said_at = now_ms()};
    if (hosting && wanted()) shown.visit[place] = visits;
    unlock();
}

/* What arrived before stays, to be read. */
static void drop_link(int place)
{
    lock();
    close(links[place].socket);
    links[place].socket = -1;
    if (hosting && wanted()) shown.visit[place] = 0;
    unlock();
    ESP_LOGI(TAG, "place %d is empty", place);
}

/* False when the UI has to catch up first. */
static bool deliver(int place, const uint8_t *data, uint8_t size)
{
    static letter_t letter;
    bool taken = true;

    letter.place = (uint8_t)place;
    letter.size = size;
    letter.visit = links[place].visit;
    memcpy(letter.data, data, size);
    lock();
    if (wanted()) taken = xQueueSend(inbox, &letter, 0) == pdTRUE;
    unlock();
    return taken;
}

/* False if it cannot be one of ours. */
static bool read_messages(int place)
{
    link_t *link = &links[place];
    size_t start = 0;

    while (start < link->used) {
        uint8_t size = link->in[start];
        if (size > AR_ROOM_MESSAGE_MAX) return false;
        if (link->used - start < (size_t)size + 1) break;
        if (size > 0 && !deliver(place, link->in + start + 1, size)) break;
        start += (size_t)size + 1;
    }
    link->used -= start;
    memmove(link->in, link->in + start, link->used);
    return true;
}

/* False when the link is over. */
static bool work_link(int place, bool ready)
{
    link_t *link = &links[place];
    uint32_t now = now_ms();

    if (link->broken) return false;
    if (ready) {
        ssize_t count = recv(link->socket, link->in + link->used, sizeof(link->in) - link->used, MSG_DONTWAIT);
        if (count == 0 || (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
        if (count > 0) {
            link->used += (size_t)count;
            link->heard_at = now;
        }
    }
    if (!read_messages(place)) return false;
    if (link->used == sizeof(link->in)) link->heard_at = now;  /* it is this side that is late */
    if (now - link->heard_at >= SILENCE_MS) return false;
    if (now - link->said_at >= HEARTBEAT_MS) {
        const uint8_t heartbeat = 0;
        link->said_at = now;
        lock();
        bool sent = send(link->socket, &heartbeat, 1, MSG_DONTWAIT) == 1;
        unlock();
        return sent;
    }
    return true;
}

/* Waits for something to read, and says if the door has someone. */
static bool work_links(int door)
{
    struct timeval wait = {.tv_usec = WAIT_MS * 1000};
    fd_set ready;
    int highest = door;

    FD_ZERO(&ready);
    if (door >= 0) FD_SET(door, &ready);
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        if (links[i].socket < 0 || links[i].used == sizeof(links[i].in)) continue;
        FD_SET(links[i].socket, &ready);
        if (links[i].socket > highest) highest = links[i].socket;
    }
    if (select(highest + 1, &ready, NULL, NULL, &wait) < 0) FD_ZERO(&ready);
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        if (links[i].socket >= 0 && !work_link(i, FD_ISSET(links[i].socket, &ready))) drop_link(i);
    }
    return door >= 0 && FD_ISSET(door, &ready);
}

/* The last messages must leave before the radio is turned off: the other side
 * closes once it has read them. */
static void say_goodbye(void)
{
    uint32_t since = now_ms();
    uint8_t rest[32];

    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        if (links[i].socket >= 0) shutdown(links[i].socket, SHUT_WR);
    }
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        while (links[i].socket >= 0 && now_ms() - since < GOODBYE_MS) {
            ssize_t count = recv(links[i].socket, rest, sizeof(rest), MSG_DONTWAIT);
            if (count == 0 || (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) break;
            if (count < 0) vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (links[i].socket >= 0) drop_link(i);
    }
}

/* ---------- radio ---------- */

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) xEventGroupSetBits(events, BIT_ADDRESS);
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        down_reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        xEventGroupSetBits(events, BIT_DOWN);
    }
}

static esp_err_t prepare(void)
{
    static bool ready;
    esp_err_t err;

    if (ready) return ESP_OK;
    if (esp_netif_get_handle_from_ifkey("WIFI_AP_DEF") == NULL && esp_netif_create_default_wifi_ap() == NULL) return ESP_ERR_NO_MEM;
    err = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, NULL);
    if (err == ESP_OK) err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    ready = err == ESP_OK;
    return err;
}

/* ---------- the board that opens the room ---------- */

static void make_code(char *code)
{
    uint32_t number;

    /* 4294967296 is not a multiple of 100000000: the last part is refused. */
    do number = esp_random(); while (number >= 4200000000u);
    snprintf(code, AR_ROOM_CODE_DIGITS + 1, "%08u", (unsigned)(number % 100000000u));
}

static esp_err_t open_network(void)
{
    wifi_config_t config = {0};
    char code[AR_ROOM_CODE_DIGITS + 1];
    esp_err_t err;

    /* The numbers of the chip are only truly random with the radio on. As a
     * client first, because a network would start without a password. */
    if ((err = esp_wifi_start()) != ESP_OK) return err;
    make_code(code);
    config.ap.ssid_len = (uint8_t)snprintf((char *)config.ap.ssid, sizeof(config.ap.ssid), NAME_PREFIX "%04X", (unsigned)(esp_random() & 0xFFFF));
    if ((err = esp_wifi_stop()) != ESP_OK) return err;
    if ((err = esp_wifi_set_mode(WIFI_MODE_AP)) != ESP_OK) return err;

    memcpy(config.ap.password, code, AR_ROOM_CODE_DIGITS);
    config.ap.channel = CHANNEL;
    config.ap.max_connection = AR_ROOM_GUESTS_MAX + 1;  /* one more, to be told that it is full */
    config.ap.authmode = WIFI_AUTH_WPA3_PSK;
    config.ap.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.ap.pmf_cfg.required = true;
    err = esp_wifi_set_config(WIFI_IF_AP, &config);
    explicit_bzero(&config, sizeof(config));
    if (err == ESP_OK) err = esp_wifi_start();
    if (err == ESP_OK) err = esp_wifi_set_inactive_time(WIFI_IF_AP, STATION_SILENCE_S);
    if (err == ESP_OK) {
        lock();
        if (wanted()) memcpy(shown.code, code, sizeof(code));
        unlock();
    }
    explicit_bzero(code, sizeof(code));
    return err;
}

static int open_door(void)
{
    const struct sockaddr_in here = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_ANY)};
    const int yes = 1;
    int door = socket(AF_INET, SOCK_STREAM, 0);

    if (door < 0) return -1;
    setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (bind(door, (const struct sockaddr *)&here, sizeof(here)) == 0 && listen(door, AR_ROOM_GUESTS_MAX) == 0) return door;
    close(door);
    return -1;
}

static void let_in(int door)
{
    struct sockaddr_in from;
    socklen_t length = sizeof(from);
    int guest = accept(door, (struct sockaddr *)&from, &length);
    int place = 0;

    if (guest < 0) return;
    /* Back before its old link was known to be dead. */
    for (int i = 0; i < AR_ROOM_GUESTS_MAX; i++) {
        if (links[i].socket >= 0 && links[i].address == from.sin_addr.s_addr) drop_link(i);
    }
    while (place < AR_ROOM_GUESTS_MAX && links[place].socket >= 0) place++;
    char answer = place < AR_ROOM_GUESTS_MAX ? ANSWER_YES : ANSWER_FULL;
    if (send(guest, &answer, 1, MSG_DONTWAIT) != 1 || answer == ANSWER_FULL) {
        close(guest);
        return;
    }
    begin_link(place, guest, from.sin_addr.s_addr);
    ESP_LOGI(TAG, "place %d is taken", place);
}

static void run_host(void)
{
    esp_err_t err = open_network();
    int door = err == ESP_OK ? open_door() : -1;

    if (door < 0) {
        ESP_LOGE(TAG, "not opened: %s", err != ESP_OK ? esp_err_to_name(err) : "port");
        set_state(AR_ROOM_FAILED);
        return;
    }
    set_state(AR_ROOM_OPEN);
    while (wanted()) {
        if (work_links(door)) let_in(door);
    }
    close(door);
}

/* ---------- the board that joins ---------- */

static int find_rooms(wifi_ap_record_t *rooms)
{
    wifi_ap_record_t *records = calloc(SCAN_RECORDS, sizeof(*records));
    int found = 0;

    for (int attempt = 0; records != NULL && attempt < SCAN_ATTEMPTS && found == 0 && wanted(); attempt++) {
        uint16_t count = SCAN_RECORDS;
        if (esp_wifi_scan_start(NULL, true) != ESP_OK || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) continue;
        for (int i = 0; i < count && found < ROOMS_MAX; i++) {  /* strongest first */
            /* With any other security it is not one of ours. */
            if (records[i].authmode != WIFI_AUTH_WPA3_PSK) continue;
            if (strncmp((const char *)records[i].ssid, NAME_PREFIX, strlen(NAME_PREFIX)) == 0) rooms[found++] = records[i];
        }
    }
    free(records);
    return found;
}

static bool is_code_problem(int reason)
{
    return reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
           reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE;
}

/* The state to stay in when it did not work, or AR_ROOM_JOINED. */
static ar_room_state_t enter_network(const wifi_ap_record_t *room, const char *code)
{
    wifi_config_t config = {0};
    ar_room_state_t result = AR_ROOM_FAILED;

    memcpy(config.sta.ssid, room->ssid, sizeof(config.sta.ssid));
    memcpy(config.sta.password, code, AR_ROOM_CODE_DIGITS);
    memcpy(config.sta.bssid, room->bssid, sizeof(config.sta.bssid));
    config.sta.bssid_set = true;
    config.sta.channel = room->primary;
    config.sta.threshold.authmode = WIFI_AUTH_WPA3_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.sta.pmf_cfg.required = true;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    explicit_bzero(&config, sizeof(config));
    if (err == ESP_OK) err = esp_wifi_set_ps(WIFI_PS_NONE);

    for (int attempt = 0; err == ESP_OK && attempt < JOIN_ATTEMPTS && wanted(); attempt++) {
        xEventGroupClearBits(events, BIT_ADDRESS | BIT_DOWN);
        if ((err = esp_wifi_connect()) != ESP_OK) break;
        EventBits_t bits = xEventGroupWaitBits(events, BIT_ADDRESS | BIT_DOWN | BIT_STOP, pdFALSE, pdFALSE, pdMS_TO_TICKS(JOIN_TIMEOUT_MS));
        if (bits & BIT_STOP) return AR_ROOM_FAILED;
        if (bits & BIT_ADDRESS) return AR_ROOM_JOINED;
        int reason = bits & BIT_DOWN ? down_reason : 0;
        ESP_LOGW(TAG, "attempt %d, reason %d", attempt + 1, reason);
        result = is_code_problem(reason) ? AR_ROOM_WRONG_CODE : AR_ROOM_FAILED;
        /* After a failure the driver can refuse every new attempt: each one
         * gets a radio that has just started. */
        esp_wifi_stop();
        err = esp_wifi_start();
        pause_ms(RETRY_MS);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "not joined: %s", esp_err_to_name(err));
    return err == ESP_OK ? result : AR_ROOM_FAILED;
}

/* The state to stay in, or AR_ROOM_JOINED with the link begun. */
static ar_room_state_t call_host(void)
{
    const struct timeval patience = {.tv_sec = ANSWER_TIMEOUT_MS / 1000};
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t own;
    char answer = 0;

    if (netif == NULL || esp_netif_get_ip_info(netif, &own) != ESP_OK) return AR_ROOM_FAILED;
    const struct sockaddr_in host = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = own.gw.addr};
    int connection = socket(AF_INET, SOCK_STREAM, 0);
    if (connection < 0) return AR_ROOM_FAILED;
    setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    if (connect(connection, (const struct sockaddr *)&host, sizeof(host)) == 0 && recv(connection, &answer, 1, 0) == 1 && answer == ANSWER_YES) {
        begin_link(0, connection, own.gw.addr);
        return AR_ROOM_JOINED;
    }
    close(connection);
    return answer == ANSWER_FULL ? AR_ROOM_FULL : AR_ROOM_FAILED;
}

static ar_room_state_t enter(const wifi_ap_record_t *room, const char *code)
{
    ar_room_state_t result = enter_network(room, code);
    return result == AR_ROOM_JOINED ? call_host() : result;
}

static void run_guest(const char *code)
{
    wifi_ap_record_t rooms[ROOMS_MAX];
    ar_room_state_t result = AR_ROOM_NOT_FOUND;
    int chosen = 0;

    if (esp_wifi_start() != ESP_OK) {
        set_state(AR_ROOM_FAILED);
        return;
    }
    int found = find_rooms(rooms);
    for (int i = 0; i < found && wanted(); i++) {
        chosen = i;
        result = enter(&rooms[i], code);
        if (result != AR_ROOM_WRONG_CODE) break;
    }
    if (result != AR_ROOM_JOINED) {
        set_state(result);
        return;
    }
    /* It worked once, so the code is right: from now on it keeps trying. */
    while (wanted()) {
        if (result == AR_ROOM_JOINED) {
            set_state(AR_ROOM_JOINED);
            while (wanted() && links[0].socket >= 0) {
                if (xEventGroupGetBits(events) & BIT_DOWN) drop_link(0);
                else work_links(-1);
            }
            if (!wanted()) break;
            set_state(AR_ROOM_LOST);
        }
        esp_wifi_disconnect();
        pause_ms(RETRY_MS);
        result = enter(&rooms[chosen], code);
    }
}

/* ---------- task ---------- */

static void room_task(void *arg)
{
    char code[AR_ROOM_CODE_DIGITS + 1];
    (void)arg;

    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        lock();
        ask_t ask = asked;
        asked = ASK_NOTHING;
        current = session;
        memcpy(code, asked_code, sizeof(code));
        explicit_bzero(asked_code, sizeof(asked_code));
        xEventGroupClearBits(events, BIT_STOP);
        unlock();
        if (ask == ASK_NOTHING) continue;

        hosting = ask == ASK_OPEN;
        if (!wifi_lend_radio()) {
            set_state(AR_ROOM_FAILED);
            continue;
        }
        if (prepare() != ESP_OK) set_state(AR_ROOM_FAILED);
        else if (hosting) run_host();
        else run_guest(code);
        explicit_bzero(code, sizeof(code));
        say_goodbye();
        esp_wifi_stop();
        esp_wifi_set_mode(WIFI_MODE_STA);
        wifi_return_radio();
    }
}

static bool start_task(void)
{
    if (task != NULL) return true;
    if (mutex == NULL) mutex = xSemaphoreCreateMutex();
    if (events == NULL) events = xEventGroupCreate();
    if (inbox == NULL) inbox = xQueueCreate(INBOX_LENGTH, sizeof(letter_t));
    if (mutex != NULL && events != NULL && inbox != NULL &&
        xTaskCreatePinnedToCore(room_task, "room", TASK_STACK, NULL, TASK_PRIORITY, &task, 1) == pdPASS) return true;
    ESP_LOGE(TAG, "no memory");
    task = NULL;
    return false;
}

static void ask_for(ask_t ask, ar_room_state_t state, const char *code)
{
    lock();
    session++;
    asked = ask;
    explicit_bzero(&shown, sizeof(shown));
    shown.state = state;
    strlcpy(asked_code, code, sizeof(asked_code));
    xQueueReset(inbox);
    xEventGroupSetBits(events, BIT_STOP);  /* whatever was running */
    unlock();
    xTaskNotifyGive(task);
}

/* ---------- called by the UI ---------- */

bool ar_hal_room_available(void) { return true; }

void ar_hal_room_open(void)
{
    if (start_task()) ask_for(ASK_OPEN, AR_ROOM_OPENING, "");
    else shown.state = AR_ROOM_FAILED;
}

void ar_hal_room_join(const char *code)
{
    if (!start_task()) shown.state = AR_ROOM_FAILED;
    else if (strlen(code) != AR_ROOM_CODE_DIGITS) ask_for(ASK_NOTHING, AR_ROOM_WRONG_CODE, "");
    else ask_for(ASK_JOIN, AR_ROOM_JOINING, code);
}

void ar_hal_room_close(void)
{
    if (task != NULL) ask_for(ASK_NOTHING, AR_ROOM_OFF, "");
    else shown.state = AR_ROOM_OFF;
}

void ar_hal_room_status(ar_room_status_t *status)
{
    if (task == NULL) {
        *status = shown;
        return;
    }
    lock();
    *status = shown;
    seen_visits = visits;
    unlock();
}

bool ar_hal_room_send(int place, const void *message, size_t size)
{
    uint8_t frame[AR_ROOM_MESSAGE_MAX + 1];
    bool sent = false;

    if (task == NULL || place < 0 || place >= AR_ROOM_GUESTS_MAX || size < 1 || size > AR_ROOM_MESSAGE_MAX) return false;
    frame[0] = (uint8_t)size;
    memcpy(frame + 1, message, size);
    lock();
    link_t *link = &links[place];
    if ((shown.state == AR_ROOM_OPEN || shown.state == AR_ROOM_JOINED) && link->socket >= 0 && !link->broken) {
        sent = send(link->socket, frame, size + 1, MSG_DONTWAIT) == (ssize_t)(size + 1);
        if (!sent) link->broken = true;  /* part of it may have left: the task ends this link */
    }
    unlock();
    return sent;
}

size_t ar_hal_room_receive(int *place, void *message)
{
    static letter_t letter;
    size_t size = 0;

    if (task == NULL) return 0;
    lock();
    while (size == 0 && xQueuePeek(inbox, &letter, 0) == pdTRUE) {
        /* First the UI has to learn, from the status, that someone new is there. */
        if ((int16_t)(seen_visits - letter.visit) < 0) break;
        xQueueReceive(inbox, &letter, 0);
        if (letter.visit != links[letter.place].visit) continue;  /* of who was there before */
        memcpy(message, letter.data, letter.size);
        *place = letter.place;
        size = letter.size;
    }
    unlock();
    return size;
}
