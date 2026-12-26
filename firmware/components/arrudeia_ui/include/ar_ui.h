#pragma once

#include "ar_icons.h"
#include "lvgl.h"

#include <stdbool.h>
#include <stdint.h>

/* ---------- design tokens ---------- */

#define AR_COLOR_BACKGROUND 0x000000
#define AR_COLOR_SURFACE    0x1A1A2E
#define AR_COLOR_FOCUS      0x3A2B6B
#define AR_COLOR_TRACK      0x262636
#define AR_COLOR_TEXT       0xFFFFFF
#define AR_COLOR_MUTED      0xA6A6B8
#define AR_COLOR_DISABLED   0x6E6E80

/* Brand colours, in wheel order. */
#define AR_COLOR_PURPLE     0x9C5CFF
#define AR_COLOR_BLUE       0x42A5F5
#define AR_COLOR_GREEN      0x06D6A0
#define AR_COLOR_YELLOW     0xF6C945
#define AR_COLOR_RED        0xE53935

/* System screens. */
#define AR_COLOR_ORANGE     0xF59E0B
#define AR_COLOR_GREY       0x6B7280

#define AR_SPACE_S 4
#define AR_SPACE_M 12

/* Smallest side of anything the finger should hit. */
#define AR_TOUCH_MIN 44

/* Montserrat with Latin-1, so Portuguese accents are available. */
LV_FONT_DECLARE(ar_font_16)
LV_FONT_DECLARE(ar_font_22)
LV_FONT_DECLARE(ar_font_32)
LV_FONT_DECLARE(ar_icons_24)
LV_FONT_DECLARE(ar_icons_36)

/* ---------- components ---------- */

lv_obj_t *ar_ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);

/* Plain container: no border, padding, background or scrolling. */
lv_obj_t *ar_ui_box(lv_obj_t *parent, int width, int height);

lv_obj_t *ar_ui_circle(lv_obj_t *parent, int diameter, uint32_t color);

/* Label near the top, inside the round safe area. */
lv_obj_t *ar_ui_title(lv_obj_t *root, const char *text);

/* Rounded button with one centred label, which is its first child. */
lv_obj_t *ar_ui_pill(lv_obj_t *parent, int width, const char *text, lv_event_cb_t on_clicked, void *user_data);

/* Round button with one icon, which is its first child. */
lv_obj_t *ar_ui_icon_button(lv_obj_t *parent, const char *icon, lv_event_cb_t on_clicked, void *user_data);

/* "Voltar" near the bottom. Closes the current screen. */
lv_obj_t *ar_ui_back_button(lv_obj_t *root);

/* Scrolling list between the title and the back button. */
lv_obj_t *ar_ui_list(lv_obj_t *root);

/* Empty row, to be filled by the caller. A tap calls on_clicked. */
lv_obj_t *ar_ui_list_row(lv_obj_t *list, lv_event_cb_t on_clicked, void *user_data);

/* Moves the outline from row focus (-1 for none) and returns the new row. */
int ar_ui_list_knob(lv_obj_t *list, int focus, int detents);

/* Ring that follows the edge of the display. Shows a value, ignores touch. */
lv_obj_t *ar_ui_edge_arc(lv_obj_t *root, int minimum, int maximum, uint32_t color);

/* ---------- menu of round icons, like a watch ---------- */

#define AR_HONEYCOMB_MAX 19

typedef struct {
    const char *name;
    const char *icon;  /* AR_ICON_*; NULL shows the first letter of name */
    uint32_t color;
} ar_honeycomb_item_t;

typedef struct {
    const ar_honeycomb_item_t *items;
    int count;
    void (*on_open)(int index);
    lv_obj_t *icons[AR_HONEYCOMB_MAX];
    lv_obj_t *name;  /* the chosen item; also opens it */
    lv_obj_t *name_label;
    int focus;       /* -1 until the knob turns */
} ar_honeycomb_t;

/* items and menu must outlive the screen. The first item is in the centre and
 * the others follow clockwise. A tap opens an icon; the knob chooses one and
 * shows its name for a moment. */
void ar_honeycomb_create(ar_honeycomb_t *menu, lv_obj_t *root, const ar_honeycomb_item_t *items,
                         int count, void (*on_open)(int index));
void ar_honeycomb_knob(ar_honeycomb_t *menu, int detents);
