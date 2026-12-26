#include "shell_screens.h"
#include "ar_parts.h"
#include "ar_ui.h"

/* What this device has, as the board states it. A row opens the screen where a
 * person can try that part. */

#define REFRESH_MS 1000

static const ar_screen_t *const screens[AR_PART_COUNT] = {
    [AR_PART_WIFI] = &shell_wifi_screen,
    [AR_PART_BLUETOOTH] = &shell_bluetooth_screen,
    [AR_PART_HAPTICS] = &shell_vibration_screen,
    [AR_PART_BATTERY] = &shell_battery_screen,
    [AR_PART_MOTION] = &shell_motion_screen,
    [AR_PART_SPEAKER] = &shell_sound_screen,
    [AR_PART_MICROPHONE] = &shell_microphone_screen,
    [AR_PART_SD_CARD] = &shell_card_screen,
};

static lv_obj_t *list;
static lv_obj_t *states[AR_PART_COUNT];
static lv_timer_t *timer;
static int focus;

static void refresh(lv_timer_t *unused)
{
    static const struct { const char *text; uint32_t color; } looks[] = {
        [AR_PART_ABSENT] = {"não tem", AR_COLOR_MUTED},
        [AR_PART_LIMITED] = {"parcial", AR_COLOR_YELLOW},
        [AR_PART_READY] = {"disponível", AR_COLOR_GREEN},
        [AR_PART_FAILED] = {"falhou", AR_COLOR_RED},
    };
    (void)unused;

    for (int part = 0; part < AR_PART_COUNT; part++) {
        ar_part_state_t state = ar_hal_part((ar_part_t)part);
        lv_label_set_text_static(states[part], looks[state].text);
        lv_obj_set_style_text_color(states[part], lv_color_hex(looks[state].color), 0);
    }
}

static void on_part(lv_event_t *event)
{
    ar_nav_push(lv_event_get_user_data(event), NULL);
}

static void parts_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    focus = -1;
    ar_ui_title(root, "Recursos");
    list = ar_ui_list(root);
    for (int part = 0; part < AR_PART_COUNT; part++) {
        bool opens = screens[part] != NULL && ar_hal_part((ar_part_t)part) != AR_PART_ABSENT;
        lv_obj_t *row = ar_ui_list_row(list, opens ? on_part : NULL, (void *)screens[part]);
        lv_obj_align(ar_ui_label(row, ar_part_name((ar_part_t)part), &ar_font_16, AR_COLOR_TEXT), LV_ALIGN_LEFT_MID, 22, 0);
        states[part] = ar_ui_label(row, "", &ar_font_16, AR_COLOR_MUTED);
        lv_obj_align(states[part], LV_ALIGN_RIGHT_MID, -22, 0);
    }
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void parts_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

static void parts_knob(void *arg, int detents)
{
    (void)arg;
    focus = ar_ui_list_knob(list, focus, detents);
}

const ar_screen_t shell_parts_screen = {
    .name = "parts",
    .create = parts_create,
    .destroy = parts_destroy,
    .knob = parts_knob,
};
