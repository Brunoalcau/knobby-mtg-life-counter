#include "app_media.h"

/* Remote control for the music of the paired phone or computer. The knob is
 * the volume. The other device does not tell its volume or what is playing, so
 * neither is shown. */

#define CHECK_MS 300
#define HINT_MS 900
#define PLAY_SIZE 112
#define SIDE_SIZE 64
#define SIDE_X 112
#define BUTTONS_Y -18
#define STEPS_MAX 5  /* for one fast turn */

typedef struct {
    lv_obj_t *controls;
    lv_obj_t *offline;
    lv_obj_t *hint;
    int hint_left_ms;
    bool ready;
} media_t;

static void show_hint(media_t *media, const char *text)
{
    lv_label_set_text(media->hint, text);
    media->hint_left_ms = HINT_MS;
}

static void show_connection(media_t *media)
{
    lv_obj_set_hidden(media->controls, !media->ready);
    lv_obj_set_hidden(media->offline, media->ready);
}

static void on_check(ar_app_context_t *app)
{
    media_t *media = ar_app_data(app);
    bool ready = ar_app_media_ready();

    if (ready != media->ready) {
        media->ready = ready;
        show_connection(media);
    }
    if (media->hint_left_ms > 0) {
        media->hint_left_ms -= CHECK_MS;
        if (media->hint_left_ms <= 0) lv_label_set_text(media->hint, "Gire para o volume");
    }
}

static void send(ar_app_context_t *app, ar_app_media_t key, const char *hint)
{
    show_hint(ar_app_data(app), ar_app_media(app, key) ? hint : "Não enviado");
}

static void on_play(lv_event_t *event) { send(lv_event_get_user_data(event), AR_APP_MEDIA_PLAY, "Tocar ou pausar"); }
static void on_next(lv_event_t *event) { send(lv_event_get_user_data(event), AR_APP_MEDIA_NEXT, "Próxima"); }
static void on_previous(lv_event_t *event) { send(lv_event_get_user_data(event), AR_APP_MEDIA_PREVIOUS, "Anterior"); }

static void media_knob(ar_app_context_t *app, int detents)
{
    media_t *media = ar_app_data(app);
    bool up = detents > 0;
    int steps = LV_MIN(LV_ABS(detents), STEPS_MAX);

    if (!media->ready) return;
    for (int i = 0; i < steps; i++) {
        send(app, up ? AR_APP_MEDIA_VOLUME_UP : AR_APP_MEDIA_VOLUME_DOWN, up ? "Volume +" : "Volume -");
    }
}

static void add_button(ar_app_context_t *app, lv_obj_t *parent, int size, int x, const char *icon,
                       uint32_t color, lv_event_cb_t callback)
{
    lv_obj_t *button = ar_ui_circle(parent, size, color);
    lv_obj_align(button, LV_ALIGN_CENTER, x, BUTTONS_Y);
    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, app);
    lv_obj_t *label = ar_ui_label(button, icon, size == PLAY_SIZE ? &ar_icons_36 : &ar_icons_24, AR_COLOR_TEXT);
    lv_obj_set_style_text_letter_space(label, 6, 0);  /* between play and pause */
    lv_obj_center(label);
}

static bool media_create(ar_app_context_t *app)
{
    media_t *media = ar_app_data(app);
    lv_obj_t *root = ar_app_root(app);

    ar_ui_title(root, "Mídia");

    media->controls = ar_ui_box(root, lv_pct(100), lv_pct(100));
    add_button(app, media->controls, SIDE_SIZE, -SIDE_X, AR_ICON_PREVIOUS, AR_COLOR_SURFACE, on_previous);
    add_button(app, media->controls, PLAY_SIZE, 0, AR_ICON_PLAY AR_ICON_PAUSE, AR_COLOR_PURPLE, on_play);
    add_button(app, media->controls, SIDE_SIZE, SIDE_X, AR_ICON_NEXT, AR_COLOR_SURFACE, on_next);
    media->hint = ar_ui_label(media->controls, "Gire para o volume", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(media->hint, LV_ALIGN_CENTER, 0, 66);

    media->offline = ar_ui_box(root, lv_pct(100), lv_pct(100));
    lv_obj_align(ar_ui_label(media->offline, AR_ICON_BLUETOOTH, &ar_icons_36, AR_COLOR_DISABLED), LV_ALIGN_CENTER, 0, -58);
    lv_obj_align(ar_ui_label(media->offline, "Nada conectado", &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -12);
    lv_obj_align(ar_ui_label(media->offline, "Conecte seu celular ou computador\nem Ajustes, Bluetooth", &ar_font_16, AR_COLOR_MUTED),
                 LV_ALIGN_CENTER, 0, 34);

    ar_ui_back_button(root);
    media->ready = ar_app_media_ready();
    show_connection(media);
    return ar_app_every(app, CHECK_MS, on_check);
}

const ar_app_t app_media = {
    .manifest = {
        .id = "com.arrudeia.media",
        .name = "Mídia",
        .version = "0.1.0",
        .icon = AR_ICON_MUSIC,
        .color = AR_COLOR_RED,
        .permissions = AR_PERMISSION_MEDIA,
        .hardware = AR_HARDWARE_BLUETOOTH,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(media_t),
    .create = media_create,
    .knob = media_knob,
};
