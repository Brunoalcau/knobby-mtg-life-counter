#include "app_clock.h"

#include <time.h>

/* Clock. The time comes from the network, or from the person. Without a
 * battery of its own, the device forgets it when it is turned off. */

#define DISPLAY_SIZE 360
#define TICK_MS 250

#define KEY_ZONE "zone"
#define HALF_HOUR 1800
#define ZONE_DEFAULT -6  /* in half hours: Brasília */
#define ZONE_MIN -24
#define ZONE_MAX 28

#define FIRST_TIME 1798286400  /* 26 Dec 2026, 12:00 UTC: where setting by hand starts */

typedef enum { ROW_HOUR, ROW_MINUTE, ROW_DAY, ROW_ZONE, ROW_COUNT } row_t;

typedef struct {
    int zone;  /* in half hours */
    bool adjusting;
    lv_obj_t *page;
    lv_obj_t *seconds;
    lv_obj_t *time;
    lv_obj_t *date;
    lv_obj_t *list;
    lv_obj_t *values[ROW_COUNT];
    int focus;
} clock_app_t;

static void open_page(ar_app_context_t *context, bool adjusting);

static void set_text(lv_obj_t *label, const char *text)
{
    if (lv_strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static struct tm local_time(const clock_app_t *app, int64_t now)
{
    time_t local = (time_t)(now + app->zone * HALF_HOUR);
    struct tm parts;

    gmtime_r(&local, &parts);
    return parts;
}

static void refresh(clock_app_t *app)
{
    static const char *const days[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
    static const char *const months[] = {"jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez"};
    int64_t now = ar_app_time();
    struct tm parts = local_time(app, now);
    char text[32];

    if (!app->adjusting) {
        if (now == 0) {
            set_text(app->time, "--:--");
            set_text(app->date, "Toque para acertar");
            return;
        }
        lv_arc_set_value(app->seconds, parts.tm_sec);
        lv_snprintf(text, sizeof(text), "%02d:%02d", parts.tm_hour, parts.tm_min);
        set_text(app->time, text);
        lv_snprintf(text, sizeof(text), "%s, %d %s", days[parts.tm_wday], parts.tm_mday, months[parts.tm_mon]);
        set_text(app->date, text);
        return;
    }
    lv_snprintf(text, sizeof(text), "%02d", parts.tm_hour);
    set_text(app->values[ROW_HOUR], text);
    lv_snprintf(text, sizeof(text), "%02d", parts.tm_min);
    set_text(app->values[ROW_MINUTE], text);
    lv_snprintf(text, sizeof(text), "%d %s %d", parts.tm_mday, months[parts.tm_mon], parts.tm_year + 1900);
    set_text(app->values[ROW_DAY], text);
    lv_snprintf(text, sizeof(text), "UTC%c%d%s", app->zone < 0 ? '-' : '+', LV_ABS(app->zone) / 2, app->zone % 2 != 0 ? ":30" : "");
    set_text(app->values[ROW_ZONE], text);
}

static void on_adjust(lv_event_t *event)
{
    if (ar_app_time() == 0) ar_app_set_time(FIRST_TIME);
    open_page(lv_event_get_user_data(event), true);
}

static void on_done(lv_event_t *event)
{
    open_page(lv_event_get_user_data(event), false);
}

static void on_row(lv_event_t *event)
{
    clock_app_t *app = ar_app_data(lv_event_get_user_data(event));
    int row = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(event));

    app->focus = ar_ui_list_knob(app->list, app->focus, row - app->focus);
}

static void build_face(ar_app_context_t *context)
{
    clock_app_t *app = ar_app_data(context);

    app->seconds = ar_ui_edge_arc(app->page, 0, 59, AR_COLOR_BLUE);
    app->time = ar_ui_label(app->page, "", &ar_font_112, AR_COLOR_TEXT);
    lv_obj_align(app->time, LV_ALIGN_CENTER, 0, -14);
    app->date = ar_ui_label(app->page, "", &ar_font_22, AR_COLOR_MUTED);
    lv_obj_align(app->date, LV_ALIGN_CENTER, 0, 66);
    lv_obj_set_clickable(app->page, true);
    lv_obj_add_event_cb(app->page, on_adjust, LV_EVENT_SHORT_CLICKED, context);
}

static void build_adjust(ar_app_context_t *context)
{
    static const char *const names[ROW_COUNT] = {"Hora", "Minuto", "Dia", "Fuso"};
    clock_app_t *app = ar_app_data(context);

    ar_ui_title(app->page, "Acertar");
    app->list = ar_ui_list(app->page);
    lv_obj_set_style_pad_row(app->list, 2, 0);
    for (int i = 0; i < ROW_COUNT; i++) {
        lv_obj_t *row = ar_ui_list_row(app->list, on_row, context);
        lv_obj_set_user_data(row, (void *)(intptr_t)i);
        lv_obj_align(ar_ui_label(row, names[i], &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_LEFT_MID, 24, 0);
        app->values[i] = ar_ui_label(row, "", &ar_font_22, AR_COLOR_TEXT);
        lv_obj_align(app->values[i], LV_ALIGN_RIGHT_MID, -24, 0);
    }
    app->focus = ar_ui_list_knob(app->list, -1, 1);
    lv_obj_align(ar_ui_pill(app->page, 112, "Pronto", on_done, context), LV_ALIGN_BOTTOM_MID, 0, -30);
}

static void open_page(ar_app_context_t *context, bool adjusting)
{
    clock_app_t *app = ar_app_data(context);

    if (app->page != NULL) {
        /* This may run inside an event of the old page. */
        lv_obj_set_hidden(app->page, true);
        lv_obj_delete_async(app->page);
    }
    app->adjusting = adjusting;
    app->page = ar_ui_box(ar_app_root(context), DISPLAY_SIZE, DISPLAY_SIZE);
    if (adjusting) build_adjust(context);
    else build_face(context);
    refresh(app);
}

static void clock_knob(ar_app_context_t *context, int detents)
{
    static const int seconds[ROW_COUNT] = {[ROW_HOUR] = 3600, [ROW_MINUTE] = 60, [ROW_DAY] = 86400};
    clock_app_t *app = ar_app_data(context);

    if (!app->adjusting) return;
    if (app->focus == ROW_ZONE) {
        app->zone = LV_CLAMP(ZONE_MIN, app->zone + detents, ZONE_MAX);
        ar_app_save(context, KEY_ZONE, app->zone);
    } else {
        ar_app_set_time(ar_app_time() + (int64_t)detents * seconds[app->focus]);
    }
    refresh(app);
}

static void on_tick(ar_app_context_t *context)
{
    refresh(ar_app_data(context));
}

static bool clock_create(ar_app_context_t *context)
{
    clock_app_t *app = ar_app_data(context);
    int zone = (int)ar_app_load(context, KEY_ZONE, ZONE_DEFAULT);

    app->zone = LV_CLAMP(ZONE_MIN, zone, ZONE_MAX);
    open_page(context, false);
    return ar_app_every(context, TICK_MS, on_tick);
}

const ar_app_t app_clock = {
    .manifest = {
        .id = "com.arrudeia.clock",
        .name = "Relógio",
        .version = "0.1.0",
        .icon = AR_ICON_CLOCK,
        .color = 0x0EA5E9,
        .permissions = AR_PERMISSION_STORAGE,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(clock_app_t),
    .create = clock_create,
    .knob = clock_knob,
};
