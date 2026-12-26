#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_ui.h"

static void on_test(lv_event_t *event)
{
    (void)event;
    ar_hal_vibrate(AR_VIBRATION_LONG);
}

static void vibration_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Vibração");
    lv_obj_align(ar_ui_label(root, AR_ICON_BELL, &ar_icons_36, AR_COLOR_PURPLE), LV_ALIGN_CENTER, 0, -66);
    lv_obj_align(ar_ui_label(root, "Gire para sentir", &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -18);
    lv_obj_align(ar_ui_label(root, "Um toque leve a cada passo", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 14);
    lv_obj_align(ar_ui_pill(root, 128, "Testar", on_test, NULL), LV_ALIGN_CENTER, 0, 66);
    ar_ui_back_button(root);
}

static void vibration_knob(void *arg, int detents)
{
    (void)arg;
    (void)detents;
    ar_hal_vibrate(AR_VIBRATION_TICK);
}

const ar_screen_t shell_vibration_screen = {
    .name = "vibration",
    .create = vibration_create,
    .knob = vibration_knob,
};
