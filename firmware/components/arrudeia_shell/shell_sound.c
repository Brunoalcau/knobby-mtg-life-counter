#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_storage.h"
#include "ar_ui.h"

#define SPACE "system"
#define KEY "volume"
#define STEP 5
#define MAXIMUM 100
#define DEFAULT 60

static lv_obj_t *arc;
static lv_obj_t *value_label;
static int volume = DEFAULT;

static void refresh(void)
{
    lv_arc_set_value(arc, volume);
    lv_label_set_text_fmt(value_label, volume > 0 ? "%d%%" : "Mudo", volume);
}

static void change(int steps)
{
    volume = LV_CLAMP(0, volume + steps * STEP, MAXIMUM);
    ar_hal_sound_volume((uint8_t)volume);
    ar_storage_set(SPACE, KEY, volume);
    refresh();
}

static void on_step_button(lv_event_t *event)
{
    change((int)(intptr_t)lv_event_get_user_data(event));
}

static void on_test(lv_event_t *event)
{
    (void)event;
    ar_hal_sound(523, 140);
    ar_hal_sound(659, 140);
    ar_hal_sound(784, 260);
}

static void sound_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    arc = ar_ui_edge_arc(root, 0, MAXIMUM, AR_COLOR_GREEN);
    ar_ui_title(root, "Som");
    value_label = ar_ui_label(root, "", &ar_font_32, AR_COLOR_TEXT);
    lv_obj_center(value_label);
    ar_ui_step_button(root, "-", -98, on_step_button, (void *)(intptr_t)-1);
    ar_ui_step_button(root, "+", 98, on_step_button, (void *)(intptr_t)1);
    lv_obj_align(ar_ui_pill(root, 112, "Testar", on_test, NULL), LV_ALIGN_CENTER, 0, 66);
    ar_ui_back_button(root);
    refresh();
}

static void sound_knob(void *arg, int detents)
{
    (void)arg;
    change(detents);
}

const ar_screen_t shell_sound_screen = {
    .name = "sound",
    .create = sound_create,
    .knob = sound_knob,
};

void shell_sound_restore(void)
{
    int saved = (int)ar_storage_get(SPACE, KEY, DEFAULT);
    volume = LV_CLAMP(0, saved, MAXIMUM);
    ar_hal_sound_volume((uint8_t)volume);
}
