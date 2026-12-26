#include "shell_screens.h"
#include "ar_hal.h"
#include "ar_storage.h"
#include "ar_ui.h"

#define SPACE "system"
#define KEY "brightness"
#define STEP 5
#define MINIMUM 5  /* the screen must stay readable */
#define MAXIMUM 100
#define DEFAULT 60

static lv_obj_t *arc;
static lv_obj_t *value_label;
static int brightness = DEFAULT;

static void apply(void)
{
    ar_hal_set_brightness((uint8_t)brightness);
}

static void refresh(void)
{
    lv_arc_set_value(arc, brightness);
    lv_label_set_text_fmt(value_label, "%d%%", brightness);
}

static void change(int steps)
{
    brightness = LV_CLAMP(MINIMUM, brightness + steps * STEP, MAXIMUM);
    apply();
    ar_storage_set(SPACE, KEY, brightness);
    refresh();
}

static void on_step_button(lv_event_t *event)
{
    change((int)(intptr_t)lv_event_get_user_data(event));
}

static void create_step_button(lv_obj_t *root, const char *text, int x, int direction)
{
    lv_obj_t *button = ar_ui_circle(root, 60, AR_COLOR_SURFACE);
    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_align(button, LV_ALIGN_CENTER, x, 0);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, on_step_button, LV_EVENT_CLICKED, (void *)(intptr_t)direction);
    lv_obj_center(ar_ui_label(button, text, &ar_font_32, AR_COLOR_TEXT));
}

static void brightness_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    arc = ar_ui_edge_arc(root, 0, MAXIMUM, AR_COLOR_YELLOW);
    ar_ui_title(root, "Brilho");
    value_label = ar_ui_label(root, "", &ar_font_32, AR_COLOR_TEXT);
    lv_obj_center(value_label);
    create_step_button(root, "-", -98, -1);
    create_step_button(root, "+", 98, 1);
    ar_ui_back_button(root);
    refresh();
}

static void brightness_knob(void *arg, int detents)
{
    (void)arg;
    change(detents);
}

const ar_screen_t shell_brightness_screen = {
    .name = "brightness",
    .create = brightness_create,
    .knob = brightness_knob,
};

void shell_brightness_scale(int percent)
{
    int scaled = brightness * percent / 100;
    ar_hal_set_brightness((uint8_t)(percent > 0 && scaled == 0 ? 1 : scaled));
}

void shell_brightness_restore(void)
{
    int saved = (int)ar_storage_get(SPACE, KEY, DEFAULT);
    brightness = LV_CLAMP(MINIMUM, saved, MAXIMUM);
    apply();
}

/* Also opens over an app, which is paused meanwhile. */
void shell_brightness_open(void)
{
    if (ar_nav_current() != &shell_brightness_screen) ar_nav_push(&shell_brightness_screen, NULL);
}
