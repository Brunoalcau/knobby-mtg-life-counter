#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_storage.h"
#include "ar_ui.h"

/* New devices can pair only while this screen is open, and only after the
 * person says that both displays show the same code. */

#define SPACE "system"
#define KEY "bluetooth"
#define REFRESH_MS 200
#define ACTIONS_Y 66

static lv_obj_t *icon;
static lv_obj_t *state_label;
static lv_obj_t *detail;
static lv_obj_t *power;
static lv_obj_t *forget;
static lv_obj_t *refuse;
static lv_obj_t *accept;
static lv_timer_t *timer;

/* What is on the display, to redraw only when it changes. */
static int shown_state;
static int shown_code;
static int shown_paired;

static bool is_on(ar_bluetooth_state_t state)
{
    return state == AR_BLUETOOTH_VISIBLE || state == AR_BLUETOOTH_PAIRING || state == AR_BLUETOOTH_CONNECTED;
}

static void refresh(lv_timer_t *unused)
{
    static const struct { const char *text; const char *detail; uint32_t color; } looks[] = {
        [AR_BLUETOOTH_OFF] = {"Desligado", "", AR_COLOR_DISABLED},
        [AR_BLUETOOTH_STARTING] = {"Ligando...", "", AR_COLOR_YELLOW},
        [AR_BLUETOOTH_VISIBLE] = {"Pronto para parear", "Procure " AR_BLUETOOTH_NAME " no outro aparelho", AR_COLOR_BLUE},
        [AR_BLUETOOTH_PAIRING] = {"", "O outro aparelho mostra este código?", AR_COLOR_YELLOW},
        [AR_BLUETOOTH_CONNECTED] = {"Conectado", "Use o app Mídia para controlar", AR_COLOR_GREEN},
        [AR_BLUETOOTH_STOPPING] = {"Desligando...", "", AR_COLOR_YELLOW},
        [AR_BLUETOOTH_UNAVAILABLE] = {"O Bluetooth não iniciou", "", AR_COLOR_RED},
    };
    ar_bluetooth_state_t state = ar_hal_bluetooth();
    int code = ar_hal_bluetooth_code();
    int paired = ar_hal_bluetooth_paired();
    (void)unused;

    if ((int)state == shown_state && code == shown_code && paired == shown_paired) return;
    shown_state = (int)state;
    shown_code = code;
    shown_paired = paired;

    bool pairing = state == AR_BLUETOOTH_PAIRING;
    bool busy = state == AR_BLUETOOTH_STARTING || state == AR_BLUETOOTH_STOPPING;
    bool can_forget = is_on(state) && !pairing && paired > 0;

    lv_obj_set_style_text_color(icon, lv_color_hex(looks[state].color), 0);
    lv_label_set_text(state_label, looks[state].text);
    if (pairing) lv_label_set_text_fmt(state_label, "%03d %03d", code / 1000, code % 1000);
    lv_obj_set_style_text_font(state_label, pairing ? &ar_font_32 : &ar_font_22, 0);
    lv_label_set_text(detail, looks[state].detail);
    lv_label_set_text(lv_obj_get_child(power, 0), is_on(state) ? "Desligar" : "Ligar");
    lv_obj_set_hidden(power, busy || pairing);
    lv_obj_align(power, LV_ALIGN_CENTER, can_forget ? -66 : 0, ACTIONS_Y);
    lv_obj_set_hidden(forget, !can_forget);
    lv_obj_set_hidden(refuse, !pairing);
    lv_obj_set_hidden(accept, !pairing);
}

static void on_power(lv_event_t *event)
{
    bool on = !is_on(ar_hal_bluetooth());
    (void)event;
    ar_hal_bluetooth_enable(on);
    ar_storage_set(SPACE, KEY, on);
    refresh(NULL);
}

static void on_forget(lv_event_t *event)
{
    (void)event;
    ar_hal_bluetooth_forget();
    refresh(NULL);
}

static void on_answer(lv_event_t *event)
{
    ar_hal_bluetooth_confirm(lv_event_get_user_data(event) != NULL);
    refresh(NULL);
}

static void bluetooth_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    shown_state = -1;
    ar_ui_title(root, "Bluetooth");
    icon = ar_ui_label(root, AR_ICON_BLUETOOTH, &ar_icons_36, AR_COLOR_TEXT);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -66);
    state_label = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(state_label, LV_ALIGN_CENTER, 0, -22);
    detail = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 14);
    power = ar_ui_pill(root, 124, "", on_power, NULL);
    forget = ar_ui_pill(root, 124, "Esquecer", on_forget, NULL);
    lv_obj_align(forget, LV_ALIGN_CENTER, 66, ACTIONS_Y);
    refuse = ar_ui_pill(root, 124, "Não", on_answer, NULL);
    lv_obj_align(refuse, LV_ALIGN_CENTER, -66, ACTIONS_Y);
    accept = ar_ui_pill(root, 124, "Sim", on_answer, root);
    lv_obj_align(accept, LV_ALIGN_CENTER, 66, ACTIONS_Y);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void bluetooth_show(void *arg)
{
    (void)arg;
    ar_hal_bluetooth_allow_pairing(true);
}

static void bluetooth_hide(void *arg)
{
    (void)arg;
    ar_hal_bluetooth_allow_pairing(false);
}

static void bluetooth_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_bluetooth_screen = {
    .name = "bluetooth",
    .create = bluetooth_create,
    .show = bluetooth_show,
    .hide = bluetooth_hide,
    .destroy = bluetooth_destroy,
};

void shell_bluetooth_restore(void)
{
    if (ar_storage_get(SPACE, KEY, 0) != 0) ar_hal_bluetooth_enable(true);
}
