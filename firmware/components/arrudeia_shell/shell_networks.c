#include "shell_screens.h"
#include "ar_hal_wifi.h"
#include "ar_ui.h"

/* Networks nearby. The knob walks the list, a tap chooses. The last row scans
 * again. */

#define REFRESH_MS 200
#define STRONG_DBM (-60)
#define MEDIUM_DBM (-75)

static ar_wifi_network_t networks[AR_WIFI_NETWORKS_MAX];
static int count;
static int focus;  /* -1 until the knob turns */
static lv_obj_t *list;
static lv_obj_t *message;
static lv_timer_t *timer;
static bool scanning;

/* Also called from a row's own event, so the rows are only replaced later. */
static void start_scan(void)
{
    ar_hal_wifi_scan();
    scanning = true;
    lv_obj_set_hidden(list, true);
    lv_label_set_text(message, "Procurando redes...");
}

static void on_scan_again(lv_event_t *event)
{
    (void)event;
    start_scan();
}

static void on_network(lv_event_t *event)
{
    ar_wifi_network_t *network = &networks[(int)(intptr_t)lv_event_get_user_data(event)];

    if (network->secured) {
        ar_nav_replace(&shell_password_screen, network);
    } else if (ar_nav_pop()) {
        ar_hal_wifi_connect(network->ssid, "");
    }
}

static void create_network_row(int index)
{
    const ar_wifi_network_t *network = &networks[index];
    lv_obj_t *row = ar_ui_list_row(list, on_network, (void *)(intptr_t)index);
    lv_obj_t *label = ar_ui_label(row, network->ssid, &ar_font_16, AR_COLOR_TEXT);
    lv_obj_t *signal = ar_ui_label(row, AR_ICON_WIFI, &ar_icons_24, AR_COLOR_TEXT);

    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(label, network->secured ? 146 : 176, lv_font_get_line_height(&ar_font_16));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);
    lv_obj_align(signal, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_obj_set_style_text_opa(signal, network->rssi >= STRONG_DBM   ? LV_OPA_COVER
                                      : network->rssi >= MEDIUM_DBM ? LV_OPA_60
                                                                    : LV_OPA_30, 0);
    if (network->secured) {
        lv_obj_align(ar_ui_label(row, AR_ICON_LOCK, &ar_icons_24, AR_COLOR_MUTED), LV_ALIGN_RIGHT_MID, -56, 0);
    }
}

static void show_networks(void)
{
    count = ar_hal_wifi_networks(networks, AR_WIFI_NETWORKS_MAX);
    focus = -1;
    lv_obj_clean(list);
    for (int i = 0; i < count; i++) create_network_row(i);
    lv_obj_t *again = ar_ui_list_row(list, on_scan_again, NULL);
    lv_obj_center(ar_ui_label(again, "Procurar de novo", &ar_font_16, AR_COLOR_MUTED));
    lv_obj_set_hidden(list, false);
    lv_obj_scroll_to_y(list, 0, false);
    lv_label_set_text(message, count > 0 ? "" : "Nenhuma rede encontrada");
}

static void refresh(lv_timer_t *unused)
{
    ar_wifi_status_t status;
    (void)unused;

    if (!scanning) return;
    ar_hal_wifi_status(&status);
    if (status.scanning) return;
    scanning = false;
    show_networks();
}

static void networks_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Redes");
    message = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_center(message);

    list = ar_ui_list(root);
    ar_ui_back_button(root);

    start_scan();
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void networks_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

static void networks_knob(void *arg, int detents)
{
    (void)arg;
    if (!scanning) focus = ar_ui_list_knob(list, focus, detents);
}

const ar_screen_t shell_networks_screen = {
    .name = "networks",
    .create = networks_create,
    .destroy = networks_destroy,
    .knob = networks_knob,
};
