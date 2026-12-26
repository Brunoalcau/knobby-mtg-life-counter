#include "shell_screens.h"
#include "ar_storage.h"
#include "ar_ui.h"

/* Turns the display off when nobody is using it. Apps and Wi-Fi go on. */

#define SPACE "system"
#define KEY "rest_s"
#define DEFAULT_S 60
#define WARNING_MS 10000  /* dimmed for this long before it goes off */
#define WARNING_PERCENT 25

typedef struct {
    const char *name;
    int32_t seconds;  /* 0 never turns the display off */
} option_t;

static const option_t options[] = {
    {"30 segundos", 30},
    {"1 minuto", 60},
    {"5 minutos", 300},
    {"Nunca", 0},
};
#define OPTION_COUNT ((int)(sizeof(options) / sizeof(options[0])))

typedef enum { LEVEL_ON, LEVEL_DIM, LEVEL_OFF } level_t;

static int32_t rest_s = DEFAULT_S;
static level_t level;
static lv_obj_t *cover;  /* exists only while the display is off */

static lv_obj_t *list;
static lv_obj_t *checks[OPTION_COUNT];
static int focus;

/* ---------- rest ---------- */

/* The touch that wakes the display must not press what is under the finger. */
static void on_cover_pressed(lv_event_t *event)
{
    (void)event;
    lv_indev_wait_release(lv_indev_active());
}

static level_t level_for(uint32_t idle_ms)
{
    uint32_t rest_ms = (uint32_t)rest_s * 1000;

    if (rest_s == 0 || idle_ms < rest_ms - WARNING_MS) return LEVEL_ON;
    return idle_ms < rest_ms ? LEVEL_DIM : LEVEL_OFF;
}

void shell_rest_process(void)
{
    level_t next = level_for(lv_display_get_inactive_time(NULL));

    if (next == level) return;
    level = next;
    shell_brightness_scale(level == LEVEL_ON ? 100 : level == LEVEL_DIM ? WARNING_PERCENT : 0);
    if (level == LEVEL_OFF) {
        cover = ar_ui_box(lv_layer_top(), LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        lv_obj_set_clickable(cover, true);
        lv_obj_add_event_cb(cover, on_cover_pressed, LV_EVENT_PRESSED, NULL);
    } else if (cover != NULL) {
        lv_obj_delete(cover);
        cover = NULL;
    }
}

bool shell_rest_wake(void)
{
    bool was_off = level == LEVEL_OFF;

    lv_display_trigger_activity(NULL);
    shell_rest_process();
    return was_off;
}

void shell_rest_restore(void)
{
    int32_t saved = ar_storage_get(SPACE, KEY, DEFAULT_S);

    for (int i = 0; i < OPTION_COUNT; i++) {
        if (options[i].seconds == saved) rest_s = saved;
    }
}

/* ---------- setting ---------- */

static void refresh(void)
{
    for (int i = 0; i < OPTION_COUNT; i++) lv_obj_set_hidden(checks[i], options[i].seconds != rest_s);
}

static void on_option(lv_event_t *event)
{
    const option_t *option = lv_event_get_user_data(event);

    rest_s = option->seconds;
    ar_storage_set(SPACE, KEY, rest_s);
    refresh();
}

static void rest_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    focus = -1;
    ar_ui_title(root, "Apagar a tela");
    list = ar_ui_list(root);
    for (int i = 0; i < OPTION_COUNT; i++) {
        lv_obj_t *row = ar_ui_list_row(list, on_option, (void *)&options[i]);
        lv_obj_align(ar_ui_label(row, options[i].name, &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_LEFT_MID, 22, 0);
        checks[i] = ar_ui_label(row, AR_ICON_CHECK, &ar_icons_24, AR_COLOR_GREEN);
        lv_obj_align(checks[i], LV_ALIGN_RIGHT_MID, -18, 0);
    }
    ar_ui_back_button(root);
    refresh();
}

static void rest_knob(void *arg, int detents)
{
    (void)arg;
    focus = ar_ui_list_knob(list, focus, detents);
}

const ar_screen_t shell_rest_screen = {
    .name = "rest",
    .create = rest_create,
    .knob = rest_knob,
};
