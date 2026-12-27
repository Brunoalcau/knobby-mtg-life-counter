#include "sim_board.h"

#include "ar_hal_http.h"
#include "ar_hal_wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A made-up Home Assistant. Answers only after DELAY_MS, so the app cannot
 * pretend the network is instant. The token never leaves this file. */

#define DELAY_MS 200
#define TOKEN "teste"
#define UNIT_COUNT 2

typedef struct {
    const char *id;
    char state[12];
    int current;
    int target;
} unit_t;

static unit_t units[UNIT_COUNT] = {
    {"climate.ar_condicionado_philco_smart", "off", 27, 24},
    {"climate.ar_quarto", "cool", 25, 22},
};

static ar_http_result_t result;
static char response[AR_HTTP_RESPONSE_MAX];
static uint32_t started_ms;
static ar_http_method_t method;
static char url[AR_HTTP_URL_MAX];
static char bearer[AR_HTTP_AUTH_MAX];
static char body[AR_HTTP_BODY_MAX];

static bool starts_with(const char *text, const char *prefix)
{
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

static unit_t *find_unit(const char *text)
{
    for (int i = 0; i < UNIT_COUNT; i++) {
        if (strstr(text, units[i].id) != NULL) return &units[i];
    }
    return NULL;
}

static int json_int(const char *json, const char *key, int fallback)
{
    char pattern[32];
    const char *found;

    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    found = strstr(json, pattern);
    if (found == NULL) return fallback;
    found = strchr(found + strlen(pattern), ':');
    return found != NULL ? atoi(found + 1) : fallback;
}

static bool json_mode(const char *json, char *mode, size_t size)
{
    const char *found = strstr(json, "\"hvac_mode\"");
    const char *start;
    const char *end;
    size_t length;

    if (found == NULL) return false;
    start = strchr(found, ':');
    if (start == NULL) return false;
    start = strchr(start, '"');
    if (start == NULL) return false;
    start++;
    end = strchr(start, '"');
    if (end == NULL) return false;
    length = (size_t)(end - start);
    if (length == 0 || length >= size) return false;
    memcpy(mode, start, length);
    mode[length] = '\0';
    return true;
}

static void write_state(const unit_t *unit)
{
    snprintf(response, sizeof(response),
             "{\"entity_id\":\"%s\",\"state\":\"%s\",\"attributes\":{"
             "\"current_temperature\":%d,\"temperature\":%d,"
             "\"min_temp\":16,\"max_temp\":30,"
             "\"hvac_modes\":[\"off\",\"cool\",\"dry\",\"fan_only\"]}}",
             unit->id, unit->state, unit->current, unit->target);
}

static void apply_service(unit_t *unit, const char *path)
{
    char mode[12];

    if (strstr(path, "/climate/turn_off") != NULL) strcpy(unit->state, "off");
    else if (strstr(path, "/climate/turn_on") != NULL) {
        if (strcmp(unit->state, "off") == 0) strcpy(unit->state, "cool");
    } else if (strstr(path, "/climate/set_hvac_mode") != NULL && json_mode(body, mode, sizeof(mode))) {
        strncpy(unit->state, mode, sizeof(unit->state) - 1);
        unit->state[sizeof(unit->state) - 1] = '\0';
    } else if (strstr(path, "/climate/set_temperature") != NULL) {
        unit->target = json_int(body, "temperature", unit->target);
        if (strcmp(unit->state, "off") == 0) strcpy(unit->state, "cool");
    }
}

static void answer(void)
{
    const char *path = strstr(url, "/api");
    unit_t *unit;

    result.status = 200;
    result.state = AR_HTTP_DONE;
    response[0] = '\0';

    if (strcmp(bearer, TOKEN) != 0) {
        result.status = 401;
        strcpy(response, "{\"message\":\"unauthorized\"}");
    } else if (path == NULL) {
        result.status = 404;
        strcpy(response, "{\"message\":\"not found\"}");
    } else if (strcmp(path, "/api/") == 0 || strcmp(path, "/api") == 0) {
        strcpy(response, "{\"message\":\"API running.\"}");
    } else if (starts_with(path, "/api/states/") && method == AR_HTTP_GET) {
        unit = find_unit(path);
        if (unit == NULL) {
            result.status = 404;
            strcpy(response, "{\"message\":\"not found\"}");
        } else {
            write_state(unit);
        }
    } else if (starts_with(path, "/api/services/") && method == AR_HTTP_POST) {
        unit = find_unit(body);
        if (unit == NULL) {
            result.status = 400;
            strcpy(response, "{\"message\":\"missing entity\"}");
        } else {
            apply_service(unit, path);
            write_state(unit);
        }
    } else {
        result.status = 404;
        strcpy(response, "{\"message\":\"not found\"}");
    }
    result.size = strlen(response);
}

static void finish_if_due(void)
{
    if (result.state == AR_HTTP_BUSY && sim_now_ms - started_ms >= DELAY_MS) answer();
}

bool ar_hal_http_start(ar_http_method_t next_method, const char *next_url, const char *next_bearer, const char *next_body)
{
    ar_wifi_status_t wifi;
    size_t url_length = next_url != NULL ? strlen(next_url) : 0;
    size_t auth_length = next_bearer != NULL ? strlen(next_bearer) : 0;
    size_t body_length = next_body != NULL ? strlen(next_body) : 0;

    finish_if_due();
    if (result.state == AR_HTTP_BUSY) return false;
    if (url_length == 0 || url_length >= AR_HTTP_URL_MAX) return false;
    if (!starts_with(next_url, "http://") && !starts_with(next_url, "https://")) return false;
    if (auth_length >= AR_HTTP_AUTH_MAX || body_length >= AR_HTTP_BODY_MAX) return false;
    ar_hal_wifi_status(&wifi);
    if (wifi.state != AR_WIFI_CONNECTED) return false;

    method = next_method;
    strcpy(url, next_url);
    strcpy(bearer, next_bearer != NULL ? next_bearer : "");
    strcpy(body, next_body != NULL ? next_body : "");
    result.state = AR_HTTP_BUSY;
    result.status = 0;
    result.size = 0;
    started_ms = sim_now_ms;
    response[0] = '\0';
    return true;
}

void ar_hal_http_result(ar_http_result_t *out)
{
    finish_if_due();
    *out = result;
}

size_t ar_hal_http_read(void *data, size_t capacity)
{
    finish_if_due();
    if (result.state != AR_HTTP_DONE || result.size > capacity) return 0;
    memcpy(data, response, result.size);
    return result.size;
}

void ar_hal_http_clear(void)
{
    result.state = AR_HTTP_IDLE;
    result.status = 0;
    result.size = 0;
    response[0] = '\0';
}

void sim_http_reset(void)
{
    strcpy(units[0].state, "off");
    units[0].current = 27;
    units[0].target = 24;
    strcpy(units[1].state, "cool");
    units[1].current = 25;
    units[1].target = 22;
    ar_hal_http_clear();
    result.state = AR_HTTP_IDLE;
}
