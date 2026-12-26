#include "shell_screens.h"
#include "ar_event.h"
#include "ar_hal.h"
#include "ar_hal_wifi.h"
#include "ar_ui.h"

/* What to read out when something goes wrong away from a computer. Never
 * shows network names. Everything counts from the last start. */

#define REFRESH_MS 1000

static lv_obj_t *details;
static lv_timer_t *timer;

static const char *describe_restart(ar_restart_t restart)
{
    switch (restart) {
    case AR_RESTART_NORMAL:     return "normal";
    case AR_RESTART_CRASH:      return "após erro";
    case AR_RESTART_FROZEN:     return "após congelar";
    case AR_RESTART_POWER_DROP: return "queda de energia";
    }
    return "";
}

static const char *describe_failure(ar_wifi_failure_t failure)
{
    switch (failure) {
    case AR_WIFI_FAILURE_NONE:       return "nenhuma";
    case AR_WIFI_FAILURE_NO_ANSWER:  return "sem resposta";
    case AR_WIFI_FAILURE_PASSWORD:   return "senha";
    case AR_WIFI_FAILURE_NOT_FOUND:  return "rede ausente";
    case AR_WIFI_FAILURE_NO_ADDRESS: return "sem endereço";
    case AR_WIFI_FAILURE_OTHER:      return "outra";
    }
    return "";
}

static void refresh(lv_timer_t *unused)
{
    ar_hal_memory_t memory = ar_hal_internal_memory();
    ar_wifi_report_t wifi;
    char free_text[40] = "não medida";
    char failure[40];
    char signal[16] = "-";
    (void)unused;

    ar_hal_wifi_report(&wifi);
    if (memory.free > 0) {
        lv_snprintf(free_text, sizeof(free_text), "%u KB (mín. %u)", (unsigned)(memory.free / 1024),
                    (unsigned)(memory.lowest / 1024));
    }
    lv_snprintf(failure, sizeof(failure), wifi.code != 0 ? "%s (%d)" : "%s", describe_failure(wifi.failure), wifi.code);
    if (wifi.rssi != 0) lv_snprintf(signal, sizeof(signal), "%d dBm", wifi.rssi);
    lv_label_set_text_fmt(details,
                          "Início: %s\nMemória: %s\nEventos perdidos: %u\n"
                          "Wi-Fi: conectou %u de %u\nFalha: %s\nSinal na falha: %s",
                          describe_restart(ar_hal_restart()), free_text, (unsigned)ar_event_dropped(),
                          (unsigned)wifi.connections, (unsigned)wifi.attempts, failure, signal);
}

static void diagnostics_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Diagnóstico");
    details = ar_ui_label(root, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_set_style_text_line_space(details, 10, 0);
    lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(details, LV_ALIGN_CENTER, 0, -4);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void diagnostics_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_diagnostics_screen = {
    .name = "diagnostics",
    .create = diagnostics_create,
    .destroy = diagnostics_destroy,
};
