#include "shell_screens.h"
#include "ar_app.h"
#include "ar_health.h"
#include "ar_ui.h"

#include <assert.h>

/* Every registered app, then the settings. */

static_assert(AR_APPS_MAX + 1 <= AR_HONEYCOMB_MAX, "the Home must have room for every app");

static ar_honeycomb_item_t items[AR_HONEYCOMB_MAX];
static ar_honeycomb_t menu;

static void open_item(int index)
{
    if (index < ar_app_count()) ar_app_open(ar_app_at(index));
    else ar_nav_push(&shell_settings_screen, NULL);
}

static void home_create(lv_obj_t *root, void *arg)
{
    int count = 0;
    (void)arg;

    for (int i = 0; i < ar_app_count(); i++) {
        const ar_app_manifest_t *manifest = &ar_app_at(i)->manifest;
        items[count++] = (ar_honeycomb_item_t){manifest->name, manifest->icon, manifest->color};
    }
    items[count++] = (ar_honeycomb_item_t){"Ajustes", AR_ICON_SETTINGS, AR_COLOR_GREY};
    ar_honeycomb_create(&menu, root, items, count, open_item);
    if (ar_health_safe_mode()) {
        ar_ui_title(root, "Modo seguro");
        lv_obj_align(ar_ui_label(root, "Desligue e ligue para sair", &ar_font_16, AR_COLOR_MUTED),
                     LV_ALIGN_CENTER, 0, 84);
    }
}

static void home_knob(void *arg, int detents)
{
    (void)arg;
    ar_honeycomb_knob(&menu, detents);
}

const ar_screen_t shell_home_screen = {
    .name = "home",
    .create = home_create,
    .knob = home_knob,
};
