#include "shell_screens.h"
#include "ar_hal.h"
#include "ar_hal_devices.h"
#include "ar_ui.h"

/* The microphone is on only while this screen says so, and never for long. */

#define REFRESH_MS 60
#define LIMIT_MS 60000
#define BAR_WIDTH 220
#define BAR_HEIGHT 16

static lv_obj_t *icon;
static lv_obj_t *state_label;
static lv_obj_t *bar;
static lv_obj_t *power_label;
static lv_timer_t *timer;
static uint32_t started_ms;
static bool on;

static void set_on(bool turn_on)
{
    on = turn_on;
    started_ms = ar_hal_millis();
    ar_hal_microphone(on);
    lv_obj_set_style_text_color(icon, lv_color_hex(on ? AR_COLOR_RED : AR_COLOR_DISABLED), 0);
    lv_label_set_text(state_label, on ? "Microfone ligado" : "Microfone desligado");
    lv_label_set_text(power_label, on ? "Desligar" : "Ligar");
    lv_obj_set_width(bar, 0);
}

static void refresh(lv_timer_t *unused)
{
    (void)unused;
    if (!on) return;
    /* The display must not go off and hide that it is listening. */
    lv_display_trigger_activity(NULL);
    if (ar_hal_part(AR_PART_MICROPHONE) == AR_PART_FAILED) {
        set_on(false);
        lv_label_set_text(state_label, "O microfone não respondeu");
    } else if (ar_hal_millis() - started_ms >= LIMIT_MS) {
        set_on(false);
    } else {
        lv_obj_set_width(bar, BAR_WIDTH * ar_hal_microphone_level() / 100);
    }
}

static void on_power(lv_event_t *event)
{
    (void)event;
    set_on(!on);
}

static void microphone_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Microfone");
    icon = ar_ui_label(root, AR_ICON_MICROPHONE, &ar_icons_36, AR_COLOR_DISABLED);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -76);
    state_label = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(state_label, LV_ALIGN_CENTER, 0, -36);

    lv_obj_t *track = ar_ui_box(root, BAR_WIDTH, BAR_HEIGHT);
    lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(AR_COLOR_TRACK), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, -2);
    bar = ar_ui_box(track, 0, BAR_HEIGHT);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(AR_COLOR_GREEN), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_align(ar_ui_label(root, "Nada é gravado nem enviado", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 24);

    lv_obj_t *power = ar_ui_pill(root, 128, "", on_power, NULL);
    lv_obj_align(power, LV_ALIGN_CENTER, 0, 66);
    power_label = lv_obj_get_child(power, 0);
    ar_ui_back_button(root);
    set_on(false);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void microphone_hide(void *arg)
{
    (void)arg;
    set_on(false);
}

static void microphone_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_microphone_screen = {
    .name = "microphone",
    .create = microphone_create,
    .hide = microphone_hide,
    .destroy = microphone_destroy,
};
