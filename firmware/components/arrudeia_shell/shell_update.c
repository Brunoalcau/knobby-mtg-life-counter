#include "shell_screens.h"
#include "ar_hal.h"
#include "ar_hal_update.h"
#include "ar_hal_wifi.h"
#include "ar_storage.h"
#include "ar_ui.h"

/* One button, whose job depends on the state. */

#define REFRESH_MS 250

static lv_obj_t *arc;
static lv_obj_t *icon;
static lv_obj_t *state_label;
static lv_obj_t *detail;
static lv_obj_t *button;
static lv_timer_t *timer;
static void (*action)(void);

static bool online(void)
{
    ar_wifi_status_t wifi;
    ar_hal_wifi_status(&wifi);
    return wifi.state == AR_WIFI_CONNECTED;
}

static void restart(void)
{
    /* A setting that cannot be saved must not hold the update back. */
    (void)ar_storage_commit();
    ar_hal_restart_now();
}

static void show(const char *state, const char *text, uint32_t color, const char *button_text, void (*on_button)(void))
{
    lv_label_set_text(state_label, state);
    lv_label_set_text(detail, text);
    lv_obj_set_style_text_color(icon, lv_color_hex(color), 0);
    action = on_button;
    lv_obj_set_hidden(button, on_button == NULL);
    if (on_button != NULL) lv_label_set_text(lv_obj_get_child(button, 0), button_text);
}

static void show_failure(ar_update_failure_t failure)
{
    static const struct { const char *title; const char *detail; } texts[] = {
        [AR_UPDATE_FAILURE_CONNECTION] = {"Falha na conexão", "Nada mudou no aparelho."},
        [AR_UPDATE_FAILURE_REFUSED] = {"Versão recusada", "O arquivo não é confiável.\nNada mudou no aparelho."},
        [AR_UPDATE_FAILURE_OTHER] = {"Não deu certo", "Nada mudou no aparelho."},
    };
    show(texts[failure].title, texts[failure].detail, AR_COLOR_RED, "Tentar de novo", ar_hal_update_check);
}

static void refresh(lv_timer_t *unused)
{
    ar_update_status_t update;
    char text[96];
    (void)unused;

    ar_hal_update_status(&update);
    lv_obj_set_hidden(arc, update.state != AR_UPDATE_DOWNLOADING);
    switch (update.state) {
    case AR_UPDATE_UNAVAILABLE:
        show("Não disponível", "Esta versão do sistema\nnão recebe atualizações.", AR_COLOR_DISABLED, NULL, NULL);
        break;
    case AR_UPDATE_CHECKING:
        show("Procurando...", "", AR_COLOR_YELLOW, NULL, NULL);
        break;
    case AR_UPDATE_DOWNLOADING:
        lv_arc_set_value(arc, update.percent);
        lv_snprintf(text, sizeof(text), "Baixando a versão %s", update.version);
        show("", text, AR_COLOR_BLUE, "Cancelar", ar_hal_update_cancel);
        lv_label_set_text_fmt(state_label, "%d%%", update.percent);
        break;
    case AR_UPDATE_READY:
        lv_snprintf(text, sizeof(text), "Reinicie para usar\na versão %s", update.version);
        show("Tudo pronto", text, AR_COLOR_GREEN, "Reiniciar", restart);
        break;
    default:
        if (!online()) {
            show("Sem Wi-Fi", "Conecte em Ajustes, Wi-Fi", AR_COLOR_DISABLED, NULL, NULL);
        } else if (update.state == AR_UPDATE_FAILED) {
            show_failure(update.failure);
        } else if (update.state == AR_UPDATE_AVAILABLE) {
            lv_snprintf(text, sizeof(text), "Versão %s\nA sua é a %s", update.version, ar_hal_board()->version);
            show("Nova versão", text, AR_COLOR_BLUE, "Baixar", ar_hal_update_download);
        } else {
            lv_snprintf(text, sizeof(text), "Versão %s", ar_hal_board()->version);
            show(update.state == AR_UPDATE_NONE ? "Tudo em dia" : "ArrudeiaOS", text,
                 update.state == AR_UPDATE_NONE ? AR_COLOR_GREEN : AR_COLOR_TEXT, "Procurar", ar_hal_update_check);
        }
    }
}

static void on_button(lv_event_t *event)
{
    (void)event;
    if (action != NULL) action();
    refresh(NULL);
}

static void update_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    arc = ar_ui_edge_arc(root, 0, 100, AR_COLOR_BLUE);
    ar_ui_title(root, "Atualização");
    icon = ar_ui_label(root, AR_ICON_DOWNLOAD, &ar_icons_36, AR_COLOR_TEXT);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -72);
    state_label = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(state_label, LV_ALIGN_CENTER, 0, -34);
    detail = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 166);
    button = ar_ui_pill(root, 160, "", on_button, NULL);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 68);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void update_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_update_screen = {
    .name = "update",
    .create = update_create,
    .destroy = update_destroy,
};
