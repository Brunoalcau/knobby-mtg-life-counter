#include "shell_screens.h"
#include "ar_ui.h"

typedef struct {
    const char *name;
    const char *icon;
    uint32_t color;
    const ar_screen_t *screen;
} setting_t;

static const setting_t settings[] = {
    {"Wi-Fi", AR_ICON_WIFI, AR_COLOR_BLUE, &shell_wifi_screen},
    {"Brilho", AR_ICON_SUN, AR_COLOR_ORANGE, &shell_brightness_screen},
    {"Descanso", AR_ICON_MOON, AR_COLOR_PURPLE, &shell_rest_screen},
    {"Som", AR_ICON_SOUND, AR_COLOR_GREEN, &shell_sound_screen},
    {"Bluetooth", AR_ICON_BLUETOOTH, AR_COLOR_BLUE, &shell_bluetooth_screen},
    {"Atualização", AR_ICON_DOWNLOAD, AR_COLOR_ORANGE, &shell_update_screen},
    {"Sistema", AR_ICON_INFO, AR_COLOR_MUTED, &shell_system_screen},
    {"Recursos", AR_ICON_BOLT, AR_COLOR_YELLOW, &shell_parts_screen},
    {"Diagnóstico", AR_ICON_LIST, AR_COLOR_GREEN, &shell_diagnostics_screen},
};
#define SETTING_COUNT (sizeof(settings) / sizeof(settings[0]))

static lv_obj_t *list;
static int focus;

static void on_setting(lv_event_t *event)
{
    const setting_t *setting = lv_event_get_user_data(event);
    ar_nav_push(setting->screen, NULL);
}

static void settings_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    focus = -1;
    ar_ui_title(root, "Ajustes");
    list = ar_ui_list(root);
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        lv_obj_t *row = ar_ui_list_row(list, on_setting, (void *)&settings[i]);
        lv_obj_align(ar_ui_label(row, settings[i].icon, &ar_icons_24, settings[i].color), LV_ALIGN_LEFT_MID, 22, 0);
        lv_obj_align(ar_ui_label(row, settings[i].name, &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_LEFT_MID, 66, 0);
    }
    ar_ui_back_button(root);
}

static void settings_knob(void *arg, int detents)
{
    (void)arg;
    focus = ar_ui_list_knob(list, focus, detents);
}

const ar_screen_t shell_settings_screen = {
    .name = "settings",
    .create = settings_create,
    .knob = settings_knob,
};
