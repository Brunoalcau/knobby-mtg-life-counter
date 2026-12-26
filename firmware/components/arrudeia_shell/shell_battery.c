#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_ui.h"

/* Shows what is measured. No percentage until the reading is calibrated. */

#define REFRESH_MS 1000

static lv_obj_t *value_label;
static lv_obj_t *note_label;
static lv_timer_t *timer;

static void refresh(lv_timer_t *unused)
{
    int millivolts = ar_hal_supply_millivolts();
    (void)unused;

    if (millivolts <= 0) {
        lv_label_set_text(value_label, "Sem leitura");
        lv_label_set_text(note_label, "");
    } else if (ar_hal_supply_cable()) {
        lv_label_set_text(value_label, "No cabo");
        lv_label_set_text(note_label, "Tire o cabo para ver\na tensão da bateria.");
    } else {
        lv_label_set_text_fmt(value_label, "%d,%02d V", millivolts / 1000, millivolts % 1000 / 10);
        lv_label_set_text(note_label, "Na bateria. Valor aproximado:\nainda não dá para saber a carga.");
    }
}

static void battery_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Bateria");
    lv_obj_align(ar_ui_label(root, AR_ICON_BATTERY, &ar_icons_36, AR_COLOR_YELLOW), LV_ALIGN_CENTER, 0, -66);
    value_label = ar_ui_label(root, "", &ar_font_32, AR_COLOR_TEXT);
    lv_obj_align(value_label, LV_ALIGN_CENTER, 0, -18);
    note_label = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(note_label, LV_ALIGN_CENTER, 0, 40);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void battery_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_battery_screen = {
    .name = "battery",
    .create = battery_create,
    .destroy = battery_destroy,
};
