#include "shell_screens.h"
#include "ar_hal_wifi.h"
#include "ar_storage.h"
#include "ar_ui.h"

#include <string.h>

#define SPACE "system"
#define KEY "wifi"
#define REFRESH_MS 200

static lv_obj_t *icon;
static lv_obj_t *name;
static lv_obj_t *detail;
static lv_obj_t *networks_button;
static lv_obj_t *forget_button;
static lv_obj_t *power_label;
static lv_obj_t *forget_label;
static lv_timer_t *timer;
static ar_wifi_status_t shown;
static bool forget_armed;

static bool is_on(const ar_wifi_status_t *status)
{
    return status->state != AR_WIFI_OFF && status->state != AR_WIFI_UNAVAILABLE;
}

static const char *describe(const ar_wifi_status_t *status)
{
    switch (status->state) {
    case AR_WIFI_OFF:            return "Desligado";
    case AR_WIFI_STARTING:       return "Ligando...";
    case AR_WIFI_IDLE:           return "Nenhuma rede escolhida";
    case AR_WIFI_CONNECTING:     return "Conectando...";
    case AR_WIFI_CONNECTED:      return "Conectado";
    case AR_WIFI_RETRYING:       return "Sem conexão. Tentando de novo";
    case AR_WIFI_WRONG_PASSWORD: return "Senha incorreta";
    case AR_WIFI_FAILED:         return "Não foi possível conectar";
    case AR_WIFI_UNAVAILABLE:    return "O Wi-Fi não iniciou";
    }
    return "";
}

static uint32_t color_of(const ar_wifi_status_t *status)
{
    switch (status->state) {
    case AR_WIFI_CONNECTED:      return AR_COLOR_GREEN;
    case AR_WIFI_CONNECTING:
    case AR_WIFI_STARTING:
    case AR_WIFI_RETRYING:       return AR_COLOR_YELLOW;
    case AR_WIFI_WRONG_PASSWORD:
    case AR_WIFI_FAILED:
    case AR_WIFI_UNAVAILABLE:    return AR_COLOR_RED;
    case AR_WIFI_OFF:            return AR_COLOR_DISABLED;
    case AR_WIFI_IDLE:           break;
    }
    return AR_COLOR_TEXT;
}

static void draw(const ar_wifi_status_t *status)
{
    bool ready = is_on(status) && status->state != AR_WIFI_STARTING;

    lv_obj_set_style_text_color(icon, lv_color_hex(color_of(status)), 0);
    lv_label_set_text(name, status->ssid[0] != '\0' ? status->ssid : "Wi-Fi");
    if (status->address[0] != '\0') {
        lv_label_set_text_fmt(detail, "%s\n%s", describe(status), status->address);
    } else {
        lv_label_set_text(detail, describe(status));
    }
    lv_obj_set_hidden(networks_button, !ready);
    lv_obj_set_hidden(forget_button, !ready || !status->saved);
    lv_label_set_text(forget_label, forget_armed ? "Confirmar" : "Esquecer");
    lv_label_set_text(power_label, is_on(status) ? "Desligar" : "Ligar");
}

static void refresh(lv_timer_t *unused)
{
    ar_wifi_status_t status;
    (void)unused;

    ar_hal_wifi_status(&status);
    if (status.state == shown.state && status.saved == shown.saved &&
        strcmp(status.ssid, shown.ssid) == 0 && strcmp(status.address, shown.address) == 0) return;
    forget_armed = false;
    shown = status;
    draw(&shown);
}

static void on_networks(lv_event_t *event)
{
    (void)event;
    ar_nav_push(&shell_networks_screen, NULL);
}

/* Typing the password again takes a while, so a stray tap must not erase it. */
static void on_forget(lv_event_t *event)
{
    (void)event;
    if (forget_armed) ar_hal_wifi_forget();
    forget_armed = !forget_armed;
    draw(&shown);
}

static void on_power(lv_event_t *event)
{
    bool turn_on = !is_on(&shown);
    (void)event;
    ar_hal_wifi_enable(turn_on);
    ar_storage_set(SPACE, KEY, turn_on);
    refresh(NULL);
}

static lv_obj_t *create_label(lv_obj_t *root, const lv_font_t *font, uint32_t color, int y)
{
    lv_obj_t *label = ar_ui_label(root, "", font, color);
    lv_obj_set_width(label, 270);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

static void wifi_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    icon = ar_ui_label(root, AR_ICON_WIFI, &ar_icons_36, AR_COLOR_TEXT);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 50);
    name = create_label(root, &ar_font_22, AR_COLOR_TEXT, 106);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(name, lv_font_get_line_height(&ar_font_22));
    detail = create_label(root, &ar_font_16, AR_COLOR_MUTED, 142);

    lv_obj_t *row = ar_ui_box(root, LV_SIZE_CONTENT, AR_TOUCH_MIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 48);
    networks_button = ar_ui_pill(row, 98, "Redes", on_networks, NULL);
    forget_button = ar_ui_pill(row, 98, "", on_forget, NULL);
    forget_label = lv_obj_get_child(forget_button, 0);
    power_label = lv_obj_get_child(ar_ui_pill(row, 98, "", on_power, NULL), 0);
    ar_ui_back_button(root);

    forget_armed = false;
    ar_hal_wifi_status(&shown);
    draw(&shown);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void wifi_show(void *arg)
{
    (void)arg;
    lv_timer_resume(timer);
    refresh(NULL);
}

static void wifi_hide(void *arg)
{
    (void)arg;
    lv_timer_pause(timer);
}

static void wifi_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_wifi_screen = {
    .name = "wifi",
    .create = wifi_create,
    .show = wifi_show,
    .hide = wifi_hide,
    .destroy = wifi_destroy,
};

void shell_wifi_restore(void)
{
    if (ar_storage_get(SPACE, KEY, 0) != 0) ar_hal_wifi_enable(true);
}
