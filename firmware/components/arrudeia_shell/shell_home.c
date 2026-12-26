#include "shell_screens.h"
#include "ar_app.h"
#include "ar_health.h"
#include "ar_storage.h"
#include "ar_ui.h"

#include <assert.h>
#include <stdbool.h>

/* Every registered app, then the settings. The finger may change that order. */

#define SPACE "home"
#define KEY_ORDER "order"  /* the id of each slot, in one value */
#define SETTINGS_ID "system.settings"

static_assert(AR_APPS_MAX + 1 <= AR_HONEYCOMB_MAX, "the Home must have room for every app");
static_assert(AR_HONEYCOMB_MAX * sizeof(int32_t) <= AR_STORAGE_DATA_MAX, "the order must fit in one saved value");

static ar_honeycomb_item_t items[AR_HONEYCOMB_MAX];
static int32_t item_ids[AR_HONEYCOMB_MAX];
static ar_honeycomb_t menu;

static int32_t hash_id(const char *id)
{
    uint32_t hash = 2166136261u;
    for (; *id != '\0'; id++) hash = (hash ^ (uint8_t)*id) * 16777619u;
    return (int32_t)hash;
}

static void save_order(void *user)
{
    int32_t order[AR_HONEYCOMB_MAX];
    (void)user;

    for (int slot = 0; slot < menu.count; slot++) order[slot] = item_ids[menu.item_at_slot[slot]];
    ar_storage_set_data(SPACE, KEY_ORDER, order, (size_t)menu.count * sizeof(order[0]));
}

static int find_item(int32_t id, const bool *used, int count)
{
    for (int i = 0; i < count; i++) {
        if (!used[i] && item_ids[i] == id) return i;
    }
    return -1;
}

static void restore_order(int count)
{
    bool used[AR_HONEYCOMB_MAX] = {false};
    int item_at_slot[AR_HONEYCOMB_MAX];
    int filled = 0;
    int32_t order[AR_HONEYCOMB_MAX];
    int saved = (int)(ar_storage_get_data(SPACE, KEY_ORDER, order, sizeof(order)) / sizeof(order[0]));

    for (int slot = 0; slot < saved; slot++) {
        int item = find_item(order[slot], used, count);
        if (item < 0) continue;
        used[item] = true;
        item_at_slot[filled++] = item;
    }
    for (int i = 0; i < count; i++) {
        if (!used[i]) item_at_slot[filled++] = i;
    }
    if (filled == count) ar_honeycomb_arrange(&menu, item_at_slot);
}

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
        items[count] = (ar_honeycomb_item_t){manifest->name, manifest->icon, manifest->color};
        item_ids[count] = hash_id(manifest->id);
        count++;
    }
    items[count] = (ar_honeycomb_item_t){"Ajustes", AR_ICON_SETTINGS, AR_COLOR_GREY};
    item_ids[count] = hash_id(SETTINGS_ID);
    count++;
    ar_honeycomb_create(&menu, root, items, count, open_item);
    ar_honeycomb_on_arrange(&menu, save_order, NULL);
    ar_honeycomb_on_pull_down(&menu, shell_brightness_open);
    restore_order(count);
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

static void home_show(void *arg)
{
    (void)arg;
    ar_nav_block_gestures(true);
}

static void home_hide(void *arg)
{
    (void)arg;
    ar_nav_block_gestures(false);
}

const ar_screen_t shell_home_screen = {
    .name = "home",
    .create = home_create,
    .show = home_show,
    .hide = home_hide,
    .knob = home_knob,
};
