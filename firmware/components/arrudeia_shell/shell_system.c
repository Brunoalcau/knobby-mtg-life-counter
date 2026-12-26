#include "shell_screens.h"
#include "ar_app.h"
#include "ar_hal.h"
#include "ar_ui.h"

#define REFRESH_MS 1000

static lv_obj_t *details;
static lv_timer_t *timer;

static void refresh(lv_timer_t *unused)
{
    uint32_t seconds = ar_hal_millis() / 1000;
    unsigned free_kb = (unsigned)(ar_hal_free_memory() / 1024);
    char memory[24] = "não medida";
    (void)unused;

    if (free_kb > 0) lv_snprintf(memory, sizeof(memory), "%u KB", free_kb);
    lv_label_set_text_fmt(details,
                          "Placa: %s\nMemória livre: %s\nApps: %d\nLigado há %u:%02u:%02u",
                          ar_hal_board()->name, memory, ar_app_count(),
                          (unsigned)(seconds / 3600), (unsigned)(seconds / 60 % 60),
                          (unsigned)(seconds % 60));
}

static void system_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Sistema");
    lv_obj_t *name = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_label_set_text_fmt(name, "ArrudeiaOS %s", ar_hal_board()->version);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -62);
    details = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_set_style_text_line_space(details, 10, 0);
    lv_obj_align(details, LV_ALIGN_CENTER, 0, 22);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void system_show(void *arg)
{
    (void)arg;
    lv_timer_resume(timer);
}

static void system_hide(void *arg)
{
    (void)arg;
    lv_timer_pause(timer);
}

static void system_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_system_screen = {
    .name = "system",
    .create = system_create,
    .show = system_show,
    .hide = system_hide,
    .destroy = system_destroy,
};
