#include "shell_screens.h"
#include "ar_hal_wifi.h"
#include "ar_storage.h"
#include "ar_hal.h"
#include "ar_ui.h"

#include <string.h>

/* Password entry. Two keyboards: a wheel for the knob, and a grid of keys
 * for the finger. The password starts hidden; Ver shows it on this screen
 * only. It leaves this file only for the Wi-Fi driver. */

#define SIDE_COUNT 2
#define SHOWN_MAX 14
#define KEY_MAX 40
#define KEY_GAP 2
#define KEYS_BOX_W 360
#define KEYS_BOX_H 128
#define KEYS_BOX_Y 160
#define KEY_EDGE 8
#define SPACE "system"
#define KEY_MODE "teclas"

typedef struct {
    const char *name;
    const char *characters;
} set_t;

static const set_t sets[] = {
    {"abc", "abcdefghijklmnopqrstuvwxyz"},
    {"ABC", "ABCDEFGHIJKLMNOPQRSTUVWXYZ"},
    {"123", "0123456789"},
    {"#$&", "!@#$%&*-_.+=?/ \"'(),:;<>[]\\^`{|}~"},
};
#define SET_COUNT ((int)(sizeof(sets) / sizeof(sets[0])))

static char ssid[AR_WIFI_SSID_SIZE];
static char password[AR_WIFI_PASSWORD_MAX + 1];
static int length;
static int set;
static int position;
static int key_focus;
static bool keyboard_mode;
static bool revealed;

static lv_obj_t *field;
static lv_obj_t *reveal_label;
static lv_obj_t *wheel_box;
static lv_obj_t *keys_box;
static lv_obj_t *wheel[2 * SIDE_COUNT + 1];
static lv_obj_t *set_buttons[SET_COUNT];
static lv_obj_t *mode_buttons[2];
static lv_obj_t *keys[KEY_MAX];
static lv_obj_t *key_labels[KEY_MAX];
static lv_obj_t *erase_label;
static lv_obj_t *connect_button;

static void on_key(lv_event_t *event);

static void wipe_password(void)
{
    volatile char *byte = password;
    for (size_t i = 0; i < sizeof(password); i++) byte[i] = '\0';
    length = 0;
}

static void type_character(char character)
{
    if (length == AR_WIFI_PASSWORD_MAX) return;
    password[length++] = character;
    password[length] = '\0';
}

static void draw_field(void)
{
    char text[SHOWN_MAX * 3 + 2] = "";
    int shown = LV_MIN(length, SHOWN_MAX);
    bool valid = length >= AR_WIFI_PASSWORD_MIN;

    if (length == 0) {
        lv_label_set_text(field, "Senha");
    } else if (revealed) {
        const char *visible = password;
        if (length > SHOWN_MAX) visible = password + length - SHOWN_MAX;
        lv_label_set_text(field, visible);
    } else {
        for (int i = 0; i < shown - 1; i++) strcat(text, "•");
        strncat(text, &password[length - 1], 1);
        lv_label_set_text(field, text);
    }
    lv_obj_set_style_text_color(field, lv_color_hex(length > 0 ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
    lv_label_set_text(reveal_label, revealed ? AR_ICON_EYE_SLASH : AR_ICON_EYE);
    lv_label_set_text(erase_label, length > 0 ? AR_ICON_BACKSPACE : AR_ICON_BACK);
    lv_obj_set_style_opa(connect_button, valid ? LV_OPA_COVER : LV_OPA_40, 0);
    lv_obj_set_clickable(connect_button, valid);
}

static void draw_wheel(void)
{
    const char *characters = sets[set].characters;
    int count = (int)strlen(characters);

    for (int i = 0; i < 2 * SIDE_COUNT + 1; i++) {
        char text[2] = {characters[(position + i - SIDE_COUNT + count) % count], '\0'};
        bool space = text[0] == ' ';
        const lv_font_t *font = space ? &ar_font_16 : i == SIDE_COUNT ? &ar_font_32 : &ar_font_22;
        lv_obj_set_style_text_font(wheel[i], font, 0);
        lv_label_set_text(wheel[i], space ? "esp." : text);
    }
}

static int columns_for(int count)
{
    if (count <= 10) return 5;
    if (count <= 28) return 7;
    return 8;
}

static int isqrt(int value)
{
    int root = 0;
    while ((root + 1) * (root + 1) <= value) root++;
    return root;
}

/* Visible width of the round display at this y, minus a small inset. */
static int row_span(int y)
{
    int dy = y - AR_DISPLAY_SIZE / 2;
    int half = isqrt((AR_DISPLAY_SIZE / 2) * (AR_DISPLAY_SIZE / 2) - dy * dy) - KEY_EDGE;
    return half > 0 ? half * 2 : 0;
}

static void draw_keys(void)
{
    const char *characters = sets[set].characters;
    int count = (int)strlen(characters);
    int columns = columns_for(count);
    int rows = (count + columns - 1) / columns;
    int key_h = (KEYS_BOX_H - (rows - 1) * KEY_GAP) / rows;

    if (key_focus >= count) key_focus = 0;
    lv_obj_clean(keys_box);
    for (int i = 0; i < KEY_MAX; i++) {
        keys[i] = NULL;
        key_labels[i] = NULL;
    }

    for (int i = 0; i < count && i < KEY_MAX; i++) {
        int column = i % columns;
        int row = i / columns;
        int first = row * columns;
        int keys_in_row = LV_MIN(columns, count - first);
        int y = row * (key_h + KEY_GAP);
        int span = row_span(KEYS_BOX_Y + y + key_h / 2);
        int key_w = (span - (keys_in_row - 1) * KEY_GAP) / keys_in_row;
        int used = keys_in_row * key_w + (keys_in_row - 1) * KEY_GAP;
        int origin_x = (KEYS_BOX_W - used) / 2;
        char glyph[2] = {characters[i], '\0'};
        bool space = characters[i] == ' ';
        bool chosen = keyboard_mode && i == key_focus;
        lv_obj_t *button = ar_ui_box(keys_box, key_w, key_h);
        lv_obj_set_pos(button, origin_x + column * (key_w + KEY_GAP), y);
        lv_obj_set_clickable(button, true);
        lv_obj_set_style_radius(button, 8, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(chosen ? AR_COLOR_FOCUS : AR_COLOR_SURFACE), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
        lv_obj_add_event_cb(button, on_key, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        keys[i] = button;
        key_labels[i] = ar_ui_label(button, "", &ar_font_16, AR_COLOR_TEXT);
        lv_label_set_text(key_labels[i], space ? "esp" : glyph);
        lv_obj_center(key_labels[i]);
    }
}

static void draw_sets(void)
{
    for (int i = 0; i < SET_COUNT; i++) {
        lv_obj_set_style_bg_color(set_buttons[i], lv_color_hex(i == set ? AR_COLOR_FOCUS : AR_COLOR_SURFACE), 0);
    }
}

static void draw_mode(void)
{
    lv_obj_set_style_bg_color(mode_buttons[0], lv_color_hex(!keyboard_mode ? AR_COLOR_FOCUS : AR_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_color(mode_buttons[1], lv_color_hex(keyboard_mode ? AR_COLOR_FOCUS : AR_COLOR_SURFACE), 0);
    if (keyboard_mode) {
        lv_obj_set_hidden(wheel_box, true);
        lv_obj_set_hidden(keys_box, false);
        draw_keys();
    } else {
        lv_obj_set_hidden(wheel_box, false);
        lv_obj_set_hidden(keys_box, true);
        draw_wheel();
    }
}

static void turn(int steps)
{
    if (keyboard_mode) {
        int count = (int)strlen(sets[set].characters);
        key_focus = ((key_focus + steps) % count + count) % count;
        draw_keys();
        return;
    }
    int count = (int)strlen(sets[set].characters);
    position = ((position + steps) % count + count) % count;
    draw_wheel();
}

static void on_type(lv_event_t *event)
{
    (void)event;
    type_character(sets[set].characters[position]);
    draw_field();
}

static void on_side(lv_event_t *event)
{
    turn((int)(intptr_t)lv_event_get_user_data(event));
}

static void on_key(lv_event_t *event)
{
    int index = (int)(intptr_t)lv_event_get_user_data(event);
    const char *characters = sets[set].characters;
    if (index < 0 || index >= (int)strlen(characters)) return;
    key_focus = index;
    type_character(characters[index]);
    draw_field();
    draw_keys();
}

static void on_set(lv_event_t *event)
{
    set = (int)(intptr_t)lv_event_get_user_data(event);
    position = 0;
    key_focus = 0;
    draw_sets();
    if (keyboard_mode) draw_keys();
    else draw_wheel();
}

static void on_mode(lv_event_t *event)
{
    keyboard_mode = (int)(intptr_t)lv_event_get_user_data(event) != 0;
    ar_storage_set(SPACE, KEY_MODE, keyboard_mode ? 1 : 0);
    draw_mode();
}

static void on_reveal(lv_event_t *event)
{
    (void)event;
    revealed = !revealed;
    draw_field();
}

static void on_erase(lv_event_t *event)
{
    (void)event;
    if (length == 0) {
        ar_nav_pop();
        return;
    }
    password[--length] = '\0';
    draw_field();
}

static void on_connect(lv_event_t *event)
{
    (void)event;
    if (length < AR_WIFI_PASSWORD_MIN || !ar_nav_pop()) return;
    ar_hal_wifi_connect(ssid, password);
}

static void create_wheel(lv_obj_t *root)
{
    static const int16_t offsets[] = {-100, -58, 0, 58, 100};

    wheel_box = ar_ui_box(root, 300, 118);
    lv_obj_align(wheel_box, LV_ALIGN_TOP_MID, 0, 148);
    for (int i = 0; i < 2 * SIDE_COUNT + 1; i++) {
        bool chosen = i == SIDE_COUNT;
        lv_obj_t *button = ar_ui_circle(wheel_box, chosen ? 64 : 40, chosen ? AR_COLOR_PURPLE : AR_COLOR_BACKGROUND);
        lv_obj_align(button, LV_ALIGN_CENTER, offsets[i], 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
        lv_obj_set_clickable(button, true);
        if (chosen) lv_obj_add_event_cb(button, on_type, LV_EVENT_CLICKED, NULL);
        else lv_obj_add_event_cb(button, on_side, LV_EVENT_CLICKED, (void *)(intptr_t)(i - SIDE_COUNT));
        wheel[i] = ar_ui_label(button, "", &ar_font_22, chosen ? AR_COLOR_TEXT : AR_COLOR_MUTED);
        lv_obj_center(wheel[i]);
    }
}

static lv_obj_t *create_row(lv_obj_t *root, int y)
{
    lv_obj_t *row = ar_ui_box(root, LV_SIZE_CONTENT, AR_TOUCH_MIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y);
    return row;
}

static void password_create(lv_obj_t *root, void *arg)
{
    const ar_wifi_network_t *network = arg;
    lv_obj_t *row;

    memcpy(ssid, network->ssid, sizeof(ssid));
    wipe_password();
    set = 0;
    position = 0;
    key_focus = 0;
    revealed = false;
    keyboard_mode = ar_storage_get(SPACE, KEY_MODE, 0) != 0;

    lv_obj_t *title = ar_ui_label(root, ssid, &ar_font_16, AR_COLOR_MUTED);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(title, 190, lv_font_get_line_height(&ar_font_16));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 26);
    field = ar_ui_label(root, "", &ar_font_22, AR_COLOR_TEXT);
    lv_label_set_long_mode(field, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(field, 220, lv_font_get_line_height(&ar_font_22));
    lv_obj_align(field, LV_ALIGN_TOP_MID, 0, 48);

    row = create_row(root, 76);
    reveal_label = lv_obj_get_child(ar_ui_icon_button(row, AR_ICON_EYE, on_reveal, NULL), 0);
    mode_buttons[0] = ar_ui_icon_button(row, AR_ICON_WHEEL, on_mode, (void *)(intptr_t)0);
    mode_buttons[1] = ar_ui_icon_button(row, AR_ICON_KEYBOARD, on_mode, (void *)(intptr_t)1);

    row = create_row(root, 114);
    for (int i = 0; i < SET_COUNT; i++) {
        set_buttons[i] = ar_ui_pill(row, 66, sets[i].name, on_set, (void *)(intptr_t)i);
    }

    create_wheel(root);
    keys_box = ar_ui_box(root, KEYS_BOX_W, KEYS_BOX_H);
    lv_obj_align(keys_box, LV_ALIGN_TOP_MID, 0, KEYS_BOX_Y);

    row = create_row(root, 292);
    erase_label = lv_obj_get_child(ar_ui_icon_button(row, AR_ICON_BACK, on_erase, NULL), 0);
    connect_button = ar_ui_icon_button(row, AR_ICON_CHECK, on_connect, NULL);

    draw_sets();
    draw_mode();
    draw_field();
}

static void password_destroy(void *arg)
{
    (void)arg;
    wipe_password();
    revealed = false;
}

static void password_knob(void *arg, int detents)
{
    (void)arg;
    turn(detents);
}

const ar_screen_t shell_password_screen = {
    .name = "password",
    .create = password_create,
    .destroy = password_destroy,
    .knob = password_knob,
};
