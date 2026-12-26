#include "ar_ui.h"

#include <string.h>

/* Up to 7 icons: one large size, group centred on the display.
 * More: a centre, a ring of 6 and an outer ring, smaller towards the edge. */
#define FIRST_RING 6
#define SMALL_GROUP (1 + FIRST_RING)
#define OUTER_RING 12

#define LARGE_SIZE 84
#define LARGE_RADIUS 92

#define CENTER_SIZE 84
#define INNER_SIZE 76
#define INNER_RADIUS 88
#define OUTER_SIZE 48
#define OUTER_RADIUS_NEAR 142  /* between two inner icons */
#define OUTER_RADIUS_FAR 152   /* straight behind an inner icon */

#define NAME_VISIBLE_MS 3000

typedef struct {
    int x;
    int y;
    int size;
} place_t;

/* Clockwise from the left. */
static place_t on_ring(int angle, int radius, int size)
{
    int16_t from_right = (int16_t)(180 + angle);
    return (place_t){
        .x = radius * lv_trigo_cos(from_right) / LV_TRIGO_SIN_MAX,
        .y = radius * lv_trigo_sin(from_right) / LV_TRIGO_SIN_MAX,
        .size = size,
    };
}

static void place_small_group(place_t *places, int count)
{
    int sum_x = 0;
    int sum_y = 0;

    places[0] = (place_t){0, 0, LARGE_SIZE};
    for (int i = 1; i < count; i++) {
        places[i] = on_ring((i - 1) * 60, LARGE_RADIUS, LARGE_SIZE);
        sum_x += places[i].x;
        sum_y += places[i].y;
    }
    for (int i = 0; i < count; i++) {
        places[i].x -= sum_x / count;
        places[i].y -= sum_y / count;
    }
}

static void place_rings(place_t *places, int count)
{
    int outer_count = count - SMALL_GROUP;

    places[0] = (place_t){0, 0, CENTER_SIZE};
    for (int i = 0; i < FIRST_RING; i++) places[1 + i] = on_ring(i * 60, INNER_RADIUS, INNER_SIZE);
    for (int i = 0; i < outer_count; i++) {
        /* Spread evenly over the 12 positions. */
        int position = i * OUTER_RING / outer_count;
        int radius = position % 2 == 0 ? OUTER_RADIUS_FAR : OUTER_RADIUS_NEAR;
        places[SMALL_GROUP + i] = on_ring(position * 30, radius, OUTER_SIZE);
    }
}

static void hide_choice(ar_honeycomb_t *menu)
{
    lv_obj_remove_state(menu->icons[menu->focus], LV_STATE_FOCUSED);
    lv_obj_set_hidden(menu->name, true);
}

static void on_icon_clicked(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);
    lv_obj_t *icon = lv_event_get_current_target_obj(event);

    for (int i = 0; i < menu->count; i++) {
        if (menu->icons[i] == icon) menu->on_open(i);
    }
}

static void on_name_clicked(lv_event_t *event)
{
    const ar_honeycomb_t *menu = lv_event_get_user_data(event);
    menu->on_open(menu->focus);
}

static void copy_first_character(char out[5], const char *text)
{
    int length = 1;
    while (length < 4 && ((uint8_t)text[length] & 0xC0) == 0x80) length++;
    memcpy(out, text, (size_t)length);
    out[length] = '\0';
}

static lv_obj_t *create_icon(ar_honeycomb_t *menu, lv_obj_t *root, const ar_honeycomb_item_t *item,
                             const place_t *place)
{
    bool large = place->size >= INNER_SIZE;
    lv_color_t color = lv_color_hex(item->color);
    lv_obj_t *icon = ar_ui_circle(root, place->size, item->color);
    lv_obj_t *drawing;

    if (item->icon != NULL) {
        drawing = ar_ui_label(icon, item->icon, large ? &ar_icons_36 : &ar_icons_24, AR_COLOR_TEXT);
    } else {
        char text[5];
        copy_first_character(text, item->name);
        drawing = ar_ui_label(icon, text, large ? &ar_font_32 : &ar_font_22, AR_COLOR_TEXT);
    }
    lv_obj_center(drawing);

    lv_obj_align(icon, LV_ALIGN_CENTER, place->x, place->y);
    lv_obj_set_style_bg_grad_color(icon, lv_color_mix(color, lv_color_black(), LV_OPA_70), 0);
    lv_obj_set_style_bg_grad_dir(icon, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(icon, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(icon, 4, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(icon, lv_color_hex(AR_COLOR_TEXT), LV_STATE_FOCUSED);
    lv_obj_set_clickable(icon, true);
    lv_obj_set_click_focusable(icon, false);
    lv_obj_add_event_cb(icon, on_icon_clicked, LV_EVENT_CLICKED, menu);
    return icon;
}

static void create_name(ar_honeycomb_t *menu, lv_obj_t *root)
{
    menu->name = ar_ui_box(root, LV_SIZE_CONTENT, AR_TOUCH_MIN);
    lv_obj_set_style_pad_hor(menu->name, 22, 0);
    lv_obj_set_style_radius(menu->name, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(menu->name, lv_color_hex(AR_COLOR_TEXT), 0);
    lv_obj_set_style_bg_opa(menu->name, LV_OPA_COVER, 0);
    lv_obj_align(menu->name, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_clickable(menu->name, true);
    lv_obj_add_event_cb(menu->name, on_name_clicked, LV_EVENT_CLICKED, menu);
    menu->name_label = ar_ui_label(menu->name, "", &ar_font_22, AR_COLOR_BACKGROUND);
    lv_obj_center(menu->name_label);
    lv_obj_set_hidden(menu->name, true);
}

void ar_honeycomb_create(ar_honeycomb_t *menu, lv_obj_t *root, const ar_honeycomb_item_t *items,
                         int count, void (*on_open)(int index))
{
    place_t places[AR_HONEYCOMB_MAX];

    LV_ASSERT(count > 0 && count <= AR_HONEYCOMB_MAX);
    *menu = (ar_honeycomb_t){.items = items, .count = count, .on_open = on_open, .focus = -1};
    if (count <= SMALL_GROUP) place_small_group(places, count);
    else place_rings(places, count);
    for (int i = 0; i < count; i++) menu->icons[i] = create_icon(menu, root, &items[i], &places[i]);
    create_name(menu, root);
}

/* The animation only measures time: it restarts with every turn and is
 * deleted together with the widget. */
static void wait_step(void *name, int32_t value)
{
    (void)name;
    (void)value;
}

static void on_wait_over(lv_anim_t *animation)
{
    hide_choice(lv_anim_get_user_data(animation));
}

static void hide_choice_later(ar_honeycomb_t *menu)
{
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, menu->name);
    lv_anim_set_exec_cb(&animation, wait_step);
    lv_anim_set_duration(&animation, NAME_VISIBLE_MS);
    lv_anim_set_user_data(&animation, menu);
    lv_anim_set_completed_cb(&animation, on_wait_over);
    lv_anim_start(&animation);
}

void ar_honeycomb_knob(ar_honeycomb_t *menu, int detents)
{
    int from = menu->focus;

    if (from >= 0) hide_choice(menu);
    else from = detents > 0 ? -1 : 0;
    menu->focus = ((from + detents) % menu->count + menu->count) % menu->count;
    lv_obj_add_state(menu->icons[menu->focus], LV_STATE_FOCUSED);
    lv_label_set_text(menu->name_label, menu->items[menu->focus].name);
    lv_obj_set_hidden(menu->name, false);
    hide_choice_later(menu);
}
