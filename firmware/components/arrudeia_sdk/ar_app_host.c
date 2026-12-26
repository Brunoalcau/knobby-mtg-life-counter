#include "ar_app_internal.h"
#include "ar_hal_devices.h"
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

static void host_destroy(void *arg)
{
    (void)arg;
    if (running.created) {
        call(running.app->stop);
        call(running.app->destroy);
    }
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
