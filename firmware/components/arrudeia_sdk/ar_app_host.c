#include "ar_app_internal.h"
#include "ar_nav.h"
#include "ar_storage.h"

#include <stdlib.h>
#include <string.h>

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

static void host_create(lv_obj_t *root, void *arg)
{
    memset(&running, 0, sizeof(running));
    running.app = arg;
    running.root = root;
    ar_app_storage_space(running.app, running.space);

    running.created = create_app();
    if (running.created) return;

    delete_timers();
    lv_obj_clean(root);
    lv_obj_center(ar_ui_label(root, "Não foi possível\nabrir este app", &ar_font_22, AR_COLOR_TEXT));
    ar_ui_back_button(root);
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
