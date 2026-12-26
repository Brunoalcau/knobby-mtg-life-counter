#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_ui.h"

#define REFRESH_MS 200

static lv_obj_t *icon;
static lv_obj_t *state_label;
static lv_obj_t *detail;
static lv_timer_t *timer;

static void refresh(lv_timer_t *unused)
{
    static const struct { const char *text; const char *detail; uint32_t color; } looks[] = {
        [AR_CARD_UNKNOWN] = {"Não verificado", "", AR_COLOR_TEXT},
        [AR_CARD_CHECKING] = {"Verificando...", "", AR_COLOR_YELLOW},
        [AR_CARD_NONE] = {"Nenhum cartão", "Coloque um cartão e tente de novo", AR_COLOR_DISABLED},
        [AR_CARD_UNREADABLE] = {"Cartão não reconhecido", "Precisa estar em FAT32", AR_COLOR_RED},
        [AR_CARD_OK] = {"Cartão pronto", "", AR_COLOR_GREEN},
    };
    ar_card_t card;
    (void)unused;

    ar_hal_card(&card);
    lv_obj_set_style_text_color(icon, lv_color_hex(looks[card.state].color), 0);
    lv_label_set_text(state_label, looks[card.state].text);
    if (card.state == AR_CARD_OK) {
        lv_label_set_text_fmt(detail, "%u MB livres de %u MB", (unsigned)card.free_mb, (unsigned)card.total_mb);
    } else {
        lv_label_set_text(detail, looks[card.state].detail);
    }
}

static void on_check(lv_event_t *event)
{
    (void)event;
    ar_hal_card_check();
    refresh(NULL);
}

static void card_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Cartão SD");
    icon = ar_ui_label(root, AR_ICON_CARD, &ar_icons_36, AR_COLOR_TEXT);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -66);
    state_label = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(state_label, LV_ALIGN_CENTER, 0, -22);
    detail = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 10);
    lv_obj_align(ar_ui_pill(root, 128, "Verificar", on_check, NULL), LV_ALIGN_CENTER, 0, 66);
    ar_ui_back_button(root);
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void card_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_card_screen = {
    .name = "card",
    .create = card_create,
    .destroy = card_destroy,
};
