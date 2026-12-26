#include "ar_ui.h"
#include "ar_nav.h"

#define EDGE_ARC_SIZE 340
#define EDGE_ARC_WIDTH 12

#define LIST_TOP 80
#define LIST_HEIGHT 200
#define ROW_WIDTH 256
#define ROW_HEIGHT 48

lv_obj_t *ar_ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

lv_obj_t *ar_ui_box(lv_obj_t *parent, int width, int height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, width, height);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    return box;
}

lv_obj_t *ar_ui_circle(lv_obj_t *parent, int diameter, uint32_t color)
{
    lv_obj_t *circle = ar_ui_box(parent, diameter, diameter);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    return circle;
}

lv_obj_t *ar_ui_title(lv_obj_t *root, const char *text)
{
    lv_obj_t *title = ar_ui_label(root, text, &ar_font_22, AR_COLOR_MUTED);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 44);
    return title;
}

lv_obj_t *ar_ui_pill(lv_obj_t *parent, int width, const char *text, lv_event_cb_t on_clicked, void *user_data)
{
    lv_obj_t *button = ar_ui_box(parent, width, AR_TOUCH_MIN);

    lv_obj_set_clickable(button, true);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(button, on_clicked, LV_EVENT_CLICKED, user_data);
    lv_obj_center(ar_ui_label(button, text, &ar_font_16, AR_COLOR_TEXT));
    return button;
}

lv_obj_t *ar_ui_icon_button(lv_obj_t *parent, const char *icon, lv_event_cb_t on_clicked, void *user_data)
{
    lv_obj_t *button = ar_ui_circle(parent, AR_TOUCH_MIN, AR_COLOR_SURFACE);

    lv_obj_set_clickable(button, true);
    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_add_event_cb(button, on_clicked, LV_EVENT_CLICKED, user_data);
    lv_obj_center(ar_ui_label(button, icon, &ar_icons_24, AR_COLOR_TEXT));
    return button;
}

lv_obj_t *ar_ui_step_button(lv_obj_t *root, const char *text, int x, lv_event_cb_t on_clicked, void *user_data)
{
    lv_obj_t *button = ar_ui_circle(root, 60, AR_COLOR_SURFACE);

    lv_obj_set_style_bg_color(button, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_align(button, LV_ALIGN_CENTER, x, 0);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, on_clicked, LV_EVENT_CLICKED, user_data);
    lv_obj_center(ar_ui_label(button, text, &ar_font_32, AR_COLOR_TEXT));
    return button;
}

static void on_back(lv_event_t *event)
{
    (void)event;
    ar_nav_pop();
}

lv_obj_t *ar_ui_back_button(lv_obj_t *root)
{
    lv_obj_t *button = ar_ui_pill(root, 112, "Voltar", on_back, NULL);
    lv_obj_align(button, LV_ALIGN_BOTTOM_MID, 0, -30);
    return button;
}

lv_obj_t *ar_ui_list(lv_obj_t *root)
{
    lv_obj_t *list = ar_ui_box(root, ROW_WIDTH + 8, LIST_HEIGHT);

    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, LIST_TOP);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(list, 8, 0);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    return list;
}

lv_obj_t *ar_ui_list_row(lv_obj_t *list, lv_event_cb_t on_clicked, void *user_data)
{
    lv_obj_t *row = ar_ui_box(list, ROW_WIDTH, ROW_HEIGHT);

    lv_obj_set_style_radius(row, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(AR_COLOR_SURFACE), 0);
    if (on_clicked != NULL) lv_obj_set_style_bg_color(row, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(row, 3, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(row, lv_color_hex(AR_COLOR_TEXT), LV_STATE_FOCUSED);
    /* Even with no action: a finger scrolls the list only from what it can press. */
    lv_obj_set_clickable(row, true);
    lv_obj_set_click_focusable(row, false);
    if (on_clicked != NULL) lv_obj_add_event_cb(row, on_clicked, LV_EVENT_CLICKED, user_data);
    return row;
}

int ar_ui_list_knob(lv_obj_t *list, int focus, int detents)
{
    int rows = (int)lv_obj_get_child_count(list);

    if (rows == 0) return -1;
    if (focus >= 0) lv_obj_remove_state(lv_obj_get_child(list, focus), LV_STATE_FOCUSED);
    focus = LV_CLAMP(0, focus + detents, rows - 1);
    lv_obj_t *row = lv_obj_get_child(list, focus);
    lv_obj_add_state(row, LV_STATE_FOCUSED);
    lv_obj_scroll_to_view(row, true);
    return focus;
}

lv_obj_t *ar_ui_edge_arc(lv_obj_t *root, int minimum, int maximum, uint32_t color)
{
    lv_obj_t *arc = lv_arc_create(root);
    lv_obj_remove_style_all(arc);
    lv_obj_set_size(arc, EDGE_ARC_SIZE, EDGE_ARC_SIZE);
    lv_obj_center(arc);
    lv_arc_set_bg_angles(arc, 135, 45);
    lv_arc_set_range(arc, minimum, maximum);
    lv_obj_set_clickable(arc, false);
    lv_obj_set_style_arc_width(arc, EDGE_ARC_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, EDGE_ARC_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(AR_COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
    return arc;
}
