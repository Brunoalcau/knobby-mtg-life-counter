#include "ar_app_internal.h"
#include "ar_hal_devices.h"
#include "ar_hal_http.h"
#include "ar_hal_room.h"
#include "ar_hal_wifi.h"
#include "ar_nav.h"
#include "ar_parts.h"
#include "ar_storage.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Apps do not see the HAL, so the SDK has its own names for the same bits. */
#define SAME(name) static_assert(AR_HARDWARE_##name == 1u << AR_PART_##name, #name)
SAME(TOUCH);
SAME(KNOB);
SAME(KNOB_BUTTON);
SAME(STORAGE);
SAME(WIFI);
SAME(BLUETOOTH);
SAME(HAPTICS);
SAME(BATTERY);
SAME(MOTION);
SAME(SPEAKER);
SAME(MICROPHONE);
SAME(SD_CARD);
static_assert(AR_PART_COUNT == 12, "a new part needs its AR_HARDWARE_*");
static_assert((int)AR_APP_MEDIA_VOLUME_UP == (int)AR_MEDIA_VOLUME_UP && (int)AR_APP_MEDIA_PLAY == (int)AR_MEDIA_PLAY &&
              (int)AR_APP_MEDIA_PREVIOUS + 1 == (int)AR_MEDIA_COUNT, "same order as ar_media_t");

static_assert(AR_APP_ROOM_CODE_DIGITS == AR_ROOM_CODE_DIGITS && AR_APP_ROOM_GUESTS_MAX == AR_ROOM_GUESTS_MAX &&
              AR_APP_ROOM_MESSAGE_MAX == AR_ROOM_MESSAGE_MAX && (int)AR_APP_ROOM_OPEN == (int)AR_ROOM_OPEN &&
              (int)AR_APP_ROOM_LOST == (int)AR_ROOM_LOST && (int)AR_APP_ROOM_FAILED == (int)AR_ROOM_FAILED, "same as ar_hal_room.h");

static_assert(AR_APP_DATA_MAX == AR_STORAGE_DATA_MAX, "same limit as the storage");
static_assert(AR_APP_HTTP_URL_MAX == AR_HTTP_URL_MAX && AR_APP_HTTP_AUTH_MAX == AR_HTTP_AUTH_MAX &&
              AR_APP_HTTP_BODY_MAX == AR_HTTP_BODY_MAX && AR_APP_HTTP_RESPONSE_MAX == AR_HTTP_RESPONSE_MAX &&
              (int)AR_APP_HTTP_GET == (int)AR_HTTP_GET && (int)AR_APP_HTTP_POST == (int)AR_HTTP_POST &&
              (int)AR_APP_HTTP_IDLE == (int)AR_HTTP_IDLE && (int)AR_APP_HTTP_FAILED == (int)AR_HTTP_FAILED,
              "same as ar_hal_http.h");

typedef struct {
    lv_timer_t *timer;
    void (*callback)(ar_app_context_t *app);
} app_timer_t;

struct ar_app_context {
    const ar_app_t *app;
    lv_obj_t *root;
    void *data;
    bool created;
    bool started;
    app_timer_t timers[AR_APP_TIMERS_MAX];
    int timer_count;
    char space[AR_APP_SPACE_SIZE];
};

/* One app at a time. root is NULL when none is open. */
static ar_app_context_t running;

static void call(void (*callback)(ar_app_context_t *))
{
    if (callback != NULL) callback(&running);
}

static void delete_timers(void)
{
    for (int i = 0; i < running.timer_count; i++) lv_timer_delete(running.timers[i].timer);
    running.timer_count = 0;
}

static bool create_app(void)
{
    if (running.app->data_size > 0) {
        running.data = calloc(1, running.app->data_size);
        if (running.data == NULL) return false;
    }
    return running.app->create(&running);
}

static void show_refusal(lv_obj_t *root, ar_part_t missing)
{
    lv_obj_t *label = ar_ui_label(root, "Não foi possível\nabrir este app", &ar_font_22, AR_COLOR_TEXT);

    if (missing != AR_PART_COUNT) {
        lv_label_set_text_fmt(label, "Este app precisa de:\n%s", ar_part_name(missing));
        lv_obj_align(ar_ui_label(root, "Não disponível neste aparelho", &ar_font_16, AR_COLOR_MUTED),
                     LV_ALIGN_CENTER, 0, 52);
    }
    lv_obj_center(label);
    ar_ui_back_button(root);
}

static void host_create(lv_obj_t *root, void *arg)
{
    memset(&running, 0, sizeof(running));
    running.app = arg;
    running.root = root;
    ar_app_storage_space(running.app, running.space);

    ar_part_t missing = ar_parts_missing(running.app->manifest.hardware);
    running.created = missing == AR_PART_COUNT && create_app();
    if (running.created) return;

    delete_timers();
    lv_obj_clean(root);
    show_refusal(root, missing);
}

static void host_show(void *arg)
{
    (void)arg;
    if (!running.created) return;
    for (int i = 0; i < running.timer_count; i++) lv_timer_resume(running.timers[i].timer);
    if (running.started) {
        call(running.app->resume);
    } else {
        running.started = true;
        call(running.app->start);
    }
}

static void host_hide(void *arg)
{
    (void)arg;
    if (!running.created) return;
    for (int i = 0; i < running.timer_count; i++) lv_timer_pause(running.timers[i].timer);
    call(running.app->pause);
}

static bool may_use_room(const ar_app_context_t *app)
{
    return (app->app->manifest.permissions & AR_PERMISSION_ROOM) != 0;
}

static void host_destroy(void *arg)
{
    (void)arg;
    if (running.created) {
        call(running.app->stop);
        call(running.app->destroy);
    }
    if (may_use_room(&running)) ar_hal_room_close();
    if ((running.app->manifest.permissions & AR_PERMISSION_NETWORK) != 0) ar_hal_http_clear();
    delete_timers();
    free(running.data);
    /* The app's widgets are deleted right after this, by the navigation. */
    memset(&running, 0, sizeof(running));
}

static void host_knob(void *arg, int detents)
{
    (void)arg;
    if (running.created && running.app->knob != NULL) running.app->knob(&running, detents);
}

static const ar_screen_t host_screen = {
    .name = "app",
    .create = host_create,
    .show = host_show,
    .hide = host_hide,
    .destroy = host_destroy,
    .knob = host_knob,
};

bool ar_app_open(const ar_app_t *app)
{
    return app != NULL && running.root == NULL && ar_nav_push(&host_screen, (void *)app);
}

lv_obj_t *ar_app_root(ar_app_context_t *app)
{
    return app->root;
}

void *ar_app_data(ar_app_context_t *app)
{
    return app->data;
}

bool ar_app_has(uint32_t hardware)
{
    return hardware >> AR_PART_COUNT == 0 && ar_parts_missing(hardware) == AR_PART_COUNT;
}

bool ar_app_motion(int *x, int *y, int *z)
{
    ar_motion_t motion;

    if (!ar_hal_motion(&motion)) return false;
    *x = motion.x;
    *y = motion.y;
    *z = motion.z;
    return true;
}

void ar_app_sound(int frequency_hz, int duration_ms)
{
    ar_hal_sound(frequency_hz, duration_ms);
}

int64_t ar_app_time(void)
{
    return ar_hal_time();
}

void ar_app_set_time(int64_t utc)
{
    ar_hal_set_time(utc);
}

int ar_app_random(int count)
{
    uint32_t value;

    if (count < 1) return 0;
    /* The last values would make the first results a little more likely. */
    const uint32_t limit = UINT32_MAX - UINT32_MAX % (uint32_t)count;
    do value = ar_hal_random(); while (value >= limit);
    return (int)(value % (uint32_t)count);
}

bool ar_app_media(ar_app_context_t *app, ar_app_media_t key)
{
    if ((app->app->manifest.permissions & AR_PERMISSION_MEDIA) == 0) return false;
    return ar_hal_media((ar_media_t)key);
}

bool ar_app_media_ready(void)
{
    return ar_hal_media_ready();
}

bool ar_app_room_available(ar_app_context_t *app)
{
    return may_use_room(app) && ar_hal_room_available();
}

void ar_app_room_open(ar_app_context_t *app)
{
    if (may_use_room(app)) ar_hal_room_open();
}

void ar_app_room_join(ar_app_context_t *app, const char *code)
{
    if (may_use_room(app)) ar_hal_room_join(code);
}

void ar_app_room_close(ar_app_context_t *app)
{
    if (may_use_room(app)) ar_hal_room_close();
}

void ar_app_room_status(ar_app_context_t *app, ar_app_room_t *room)
{
    ar_room_status_t status = {.state = AR_ROOM_OFF};

    if (may_use_room(app)) ar_hal_room_status(&status);
    room->state = (ar_app_room_state_t)status.state;
    memcpy(room->code, status.code, sizeof(room->code));
    memcpy(room->visit, status.visit, sizeof(room->visit));
}

bool ar_app_room_send(ar_app_context_t *app, int place, const void *message, size_t size)
{
    return may_use_room(app) && ar_hal_room_send(place, message, size);
}

size_t ar_app_room_receive(ar_app_context_t *app, int *place, void *message)
{
    return may_use_room(app) ? ar_hal_room_receive(place, message) : 0;
}

static bool may_use_network(const ar_app_context_t *app)
{
    return app != NULL && (app->app->manifest.permissions & AR_PERMISSION_NETWORK) != 0;
}

bool ar_app_online(ar_app_context_t *app)
{
    ar_wifi_status_t wifi;

    if (!may_use_network(app)) return false;
    ar_hal_wifi_status(&wifi);
    return wifi.state == AR_WIFI_CONNECTED;
}

bool ar_app_http_start(ar_app_context_t *app, ar_app_http_method_t method, const char *url,
                       const char *bearer, const char *body)
{
    if (!may_use_network(app)) return false;
    return ar_hal_http_start((ar_http_method_t)method, url, bearer, body);
}

void ar_app_http_result(ar_app_context_t *app, ar_app_http_result_t *result)
{
    ar_http_result_t raw = {.state = AR_HTTP_IDLE};

    if (may_use_network(app)) ar_hal_http_result(&raw);
    result->state = (ar_app_http_state_t)raw.state;
    result->status = raw.status;
    result->size = raw.size;
}

size_t ar_app_http_read(ar_app_context_t *app, void *data, size_t capacity)
{
    return may_use_network(app) ? ar_hal_http_read(data, capacity) : 0;
}

void ar_app_http_clear(ar_app_context_t *app)
{
    if (may_use_network(app)) ar_hal_http_clear();
}

void ar_app_exit(ar_app_context_t *app)
{
    (void)app;
    ar_nav_pop();
}

static void on_timer(lv_timer_t *timer)
{
    const app_timer_t *entry = lv_timer_get_user_data(timer);
    entry->callback(&running);
}

bool ar_app_every(ar_app_context_t *app, uint32_t period_ms, void (*callback)(ar_app_context_t *))
{
    if (app->timer_count == AR_APP_TIMERS_MAX) return false;
    app_timer_t *entry = &app->timers[app->timer_count];
    entry->callback = callback;
    entry->timer = lv_timer_create(on_timer, period_ms, entry);
    if (entry->timer == NULL) return false;
    app->timer_count++;
    return true;
}

int32_t ar_app_load(ar_app_context_t *app, const char *key, int32_t fallback)
{
    if ((app->app->manifest.permissions & AR_PERMISSION_STORAGE) == 0) return fallback;
    return ar_storage_get(app->space, key, fallback);
}

bool ar_app_save(ar_app_context_t *app, const char *key, int32_t value)
{
    if ((app->app->manifest.permissions & AR_PERMISSION_STORAGE) == 0) return false;
    return ar_storage_set(app->space, key, value);
}

size_t ar_app_load_data(ar_app_context_t *app, const char *key, void *data, size_t capacity)
{
    if ((app->app->manifest.permissions & AR_PERMISSION_STORAGE) == 0) return 0;
    return ar_storage_get_data(app->space, key, data, capacity);
}

bool ar_app_save_data(ar_app_context_t *app, const char *key, const void *data, size_t size)
{
    if ((app->app->manifest.permissions & AR_PERMISSION_STORAGE) == 0) return false;
    return ar_storage_set_data(app->space, key, data, size);
}
