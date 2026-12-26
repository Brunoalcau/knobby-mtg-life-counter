#include "ar_ui.h"
#include "ar_nav.h"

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
#define DRAG_START_PX 8
#define PAN_LIMIT 96
#define PULL_EDGE 40
#define PULL_DISTANCE 48
#define FISHEYE_MIN 150  /* of 256, size at the rim */
#define PHYSICS_MS 16
#define SPRING_DIV 3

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

static int item_of(const ar_honeycomb_t *menu, lv_obj_t *icon)
{
    for (int i = 0; i < menu->count; i++) {
        if (menu->icons[i] == icon) return i;
    }
    return -1;
}

static void hide_choice(ar_honeycomb_t *menu)
{
    if (menu->focus < 0) return;
    lv_obj_remove_state(menu->icons[menu->focus], LV_STATE_FOCUSED);
    lv_obj_set_hidden(menu->name, true);
    menu->focus = -1;
}

static void keep_icon_order(ar_honeycomb_t *menu)
{
    for (int i = 0; i < menu->count; i++) lv_obj_move_to_index(menu->icons[i], i);
    lv_obj_move_foreground(menu->name);
    lv_obj_move_foreground(menu->done);
}

static int clamp_pan(int value)
{
    if (value < -PAN_LIMIT) return -PAN_LIMIT;
    if (value > PAN_LIMIT) return PAN_LIMIT;
    return value;
}

static void slot_center(const ar_honeycomb_t *menu, int slot, int *x, int *y)
{
    *x = 180 + menu->pan_x + menu->slot_x[slot];
    *y = 180 + menu->pan_y + menu->slot_y[slot];
}

static int shown_size(const ar_honeycomb_t *menu, int slot)
{
    int x;
    int y;
    int dx;
    int dy;
    int dist;
    int scale;
    int size;

    slot_center(menu, slot, &x, &y);
    dx = x - 180;
    dy = y - 180;
    dist = (int)lv_sqrt32((uint32_t)(dx * dx + dy * dy));
    scale = 256 - dist;
    if (scale < FISHEYE_MIN) scale = FISHEYE_MIN;
    size = menu->slot_size[slot] * scale / 256;
    if (size < AR_TOUCH_MIN) size = AR_TOUCH_MIN;
    return size;
}

static void paint_item(ar_honeycomb_t *menu, int item)
{
    int slot = menu->slot_of[item];
    int size = shown_size(menu, slot);
    bool large = size >= INNER_SIZE;
    lv_obj_t *icon = menu->icons[item];
    lv_obj_t *drawing = lv_obj_get_child(icon, 0);

    lv_obj_set_size(icon, size, size);
    lv_obj_align(icon, LV_ALIGN_CENTER, menu->pan_x + menu->slot_x[slot], menu->pan_y + menu->slot_y[slot]);
    lv_obj_set_style_translate_x(icon, 0, 0);
    lv_obj_set_style_translate_y(icon, 0, 0);
    lv_obj_set_style_transform_rotation(icon, 0, 0);
    if (menu->items[item].icon != NULL) {
        lv_obj_set_style_text_font(drawing, large ? &ar_icons_36 : &ar_icons_24, 0);
    } else {
        lv_obj_set_style_text_font(drawing, large ? &ar_font_32 : &ar_font_22, 0);
    }
    lv_obj_center(drawing);
}

static void paint_all(ar_honeycomb_t *menu)
{
    for (int i = 0; i < menu->count; i++) paint_item(menu, i);
}

static int nearest_slot(const ar_honeycomb_t *menu, int x, int y);

static int approach(int current, int target)
{
    int delta = target - current;

    if (delta > -2 && delta < 2) return target;
    return current + delta / SPRING_DIV;
}

static void read_visual(ar_honeycomb_t *menu, int item)
{
    lv_area_t area;

    lv_obj_update_layout(menu->icons[item]);
    lv_obj_get_coords(menu->icons[item], &area);
    menu->vis_x[item] = (int16_t)((area.x1 + area.x2) / 2);
    menu->vis_y[item] = (int16_t)((area.y1 + area.y2) / 2);
}

static void place_visual(ar_honeycomb_t *menu, int item, int x, int y)
{
    int slot = menu->slot_of[item];
    int size = shown_size(menu, slot);
    bool large = size >= INNER_SIZE;
    lv_obj_t *icon = menu->icons[item];
    lv_obj_t *drawing = lv_obj_get_child(icon, 0);

    menu->vis_x[item] = (int16_t)x;
    menu->vis_y[item] = (int16_t)y;
    lv_obj_set_size(icon, size, size);
    lv_obj_align(icon, LV_ALIGN_CENTER, x - 180, y - 180);
    if (menu->items[item].icon != NULL) {
        lv_obj_set_style_text_font(drawing, large ? &ar_icons_36 : &ar_icons_24, 0);
    } else {
        lv_obj_set_style_text_font(drawing, large ? &ar_font_32 : &ar_font_22, 0);
    }
    lv_obj_center(drawing);
}

static void claim_slot(ar_honeycomb_t *menu, int slot)
{
    int item = menu->dragging;
    int from = menu->slot_of[item];
    int other;

    if (item < 0 || slot == from) return;
    other = menu->item_at_slot[slot];
    menu->item_at_slot[from] = (int8_t)other;
    menu->item_at_slot[slot] = (int8_t)item;
    menu->slot_of[other] = (int8_t)from;
    menu->slot_of[item] = (int8_t)slot;
    if (menu->on_arrange != NULL) menu->on_arrange(menu->arrange_user);
}

static void push_from_drag(const ar_honeycomb_t *menu, int item, int *x, int *y)
{
    int dx = *x - menu->drag_x;
    int dy = *y - menu->drag_y;
    int dist = (int)lv_sqrt32((uint32_t)(dx * dx + dy * dy));
    int reach = (lv_obj_get_width(menu->icons[menu->dragging]) + lv_obj_get_width(menu->icons[item])) / 2;
    int push;

    if (dist == 0) {
        *x += reach / 2;
        return;
    }
    if (dist >= reach) return;
    push = reach - dist;
    *x += dx * push / dist;
    *y += dy * push / dist;
}

static void step_physics(ar_honeycomb_t *menu)
{
    if (menu->dragging >= 0 && menu->following) {
        claim_slot(menu, nearest_slot(menu, menu->drag_x, menu->drag_y));
        place_visual(menu, menu->dragging, menu->drag_x, menu->drag_y);
        lv_obj_move_foreground(menu->icons[menu->dragging]);
    }
    for (int item = 0; item < menu->count; item++) {
        int target_x;
        int target_y;

        if (item == menu->dragging) continue;
        slot_center(menu, menu->slot_of[item], &target_x, &target_y);
        if (menu->dragging >= 0 && menu->following) push_from_drag(menu, item, &target_x, &target_y);
        place_visual(menu, item, approach(menu->vis_x[item], target_x), approach(menu->vis_y[item], target_y));
    }
}

static void stop_physics(ar_honeycomb_t *menu)
{
    if (menu->physics == NULL) return;
    lv_timer_delete(menu->physics);
    menu->physics = NULL;
}

static void on_physics(lv_timer_t *timer)
{
    step_physics(lv_timer_get_user_data(timer));
}

static void start_physics(ar_honeycomb_t *menu)
{
    for (int item = 0; item < menu->count; item++) read_visual(menu, item);
    if (menu->physics != NULL) return;
    menu->physics = lv_timer_create(on_physics, PHYSICS_MS, menu);
}

static void enter_edit(ar_honeycomb_t *menu)
{
    if (menu->editing) return;
    hide_choice(menu);
    menu->editing = true;
    lv_obj_set_hidden(menu->done, false);
    ar_nav_block_gestures(true);
}

static void leave_edit(ar_honeycomb_t *menu)
{
    if (!menu->editing) return;
    stop_physics(menu);
    menu->editing = false;
    menu->dragging = -1;
    menu->following = false;
    lv_obj_set_hidden(menu->done, true);
    paint_all(menu);
    keep_icon_order(menu);
}

static int nearest_slot(const ar_honeycomb_t *menu, int x, int y)
{
    int best = 0;
    int best_distance = 0x7fffffff;

    for (int slot = 0; slot < menu->count; slot++) {
        int cx;
        int cy;
        int dx;
        int dy;
        int distance;

        slot_center(menu, slot, &cx, &cy);
        dx = x - cx;
        dy = y - cy;
        distance = dx * dx + dy * dy;
        if (distance < best_distance) {
            best_distance = distance;
            best = slot;
        }
    }
    return best;
}

static void follow_finger(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point;

    if (indev == NULL || menu->dragging < 0) return;
    lv_indev_get_point(indev, &point);
    if (!menu->following) start_physics(menu);
    menu->drag_x = (int16_t)point.x;
    menu->drag_y = (int16_t)point.y;
    menu->following = true;
    step_physics(menu);
}

static void drop_item(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point = {180, 180};
    int item = menu->dragging;

    if (item < 0) return;
    if (indev != NULL) lv_indev_get_point(indev, &point);
    menu->drag_x = (int16_t)point.x;
    menu->drag_y = (int16_t)point.y;
    if (menu->following) claim_slot(menu, nearest_slot(menu, point.x, point.y));
    menu->dragging = -1;
    menu->following = false;
    stop_physics(menu);
    paint_all(menu);
    keep_icon_order(menu);
}

static void on_icon_clicked(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);

    if (menu->ignore_click || menu->editing) {
        menu->ignore_click = false;
        return;
    }
    if (menu->on_open == NULL) return;
    int item = item_of(menu, lv_event_get_current_target_obj(event));
    if (item >= 0) menu->on_open(item);
}

static void remember_press(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point = {0, 0};

    if (indev != NULL) lv_indev_get_point(indev, &point);
    menu->press_x = (int16_t)point.x;
    menu->press_y = (int16_t)point.y;
    menu->following = false;
    menu->panning = false;
    menu->pulling = false;
    menu->press_on_icon = -1;
    menu->pan_from_x = menu->pan_x;
    menu->pan_from_y = menu->pan_y;
}

static bool finger_moved(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point;
    int dx;
    int dy;

    if (indev == NULL) return false;
    lv_indev_get_point(indev, &point);
    dx = point.x - menu->press_x;
    dy = point.y - menu->press_y;
    return dx * dx + dy * dy >= DRAG_START_PX * DRAG_START_PX;
}

static void pan_to_finger(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point;

    if (indev == NULL) return;
    lv_indev_get_point(indev, &point);
    menu->pan_x = (int16_t)clamp_pan(menu->pan_from_x + point.x - menu->press_x);
    menu->pan_y = (int16_t)clamp_pan(menu->pan_from_y + point.y - menu->press_y);
    paint_all(menu);
}

static bool pull_from_top(ar_honeycomb_t *menu, lv_event_t *event)
{
    lv_indev_t *indev = lv_event_get_indev(event);
    lv_point_t point;
    int dx;
    int dy;

    if (menu->editing || menu->press_y > PULL_EDGE || indev == NULL) return false;
    lv_indev_get_point(indev, &point);
    dx = point.x - menu->press_x;
    dy = point.y - menu->press_y;
    return dy >= PULL_DISTANCE && dy > LV_ABS(dx);
}

static void follow_or_pan(ar_honeycomb_t *menu, lv_event_t *event)
{
    if (menu->pulling) return;
    if (pull_from_top(menu, event)) {
        lv_indev_t *indev = lv_event_get_indev(event);
        menu->pulling = true;
        menu->ignore_click = true;
        if (menu->on_pull_down != NULL) menu->on_pull_down();
        if (indev != NULL) lv_indev_wait_release(indev);
        return;
    }
    if (menu->press_on_icon >= 0) {
        if (!menu->following && !finger_moved(menu, event)) return;
        if (!menu->editing) enter_edit(menu);
        menu->dragging = menu->press_on_icon;
        menu->ignore_click = true;
        follow_finger(menu, event);
        return;
    }
    if (menu->editing && menu->dragging >= 0) {
        if (!menu->following && !finger_moved(menu, event)) return;
        follow_finger(menu, event);
        return;
    }
    if (!menu->panning && !finger_moved(menu, event)) return;
    menu->panning = true;
    menu->ignore_click = true;
    hide_choice(menu);
    pan_to_finger(menu, event);
}

static void end_pan(ar_honeycomb_t *menu)
{
    menu->panning = false;
    menu->pulling = false;
}

static void on_icon_pressed(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);
    int item = item_of(menu, lv_event_get_current_target_obj(event));

    menu->ignore_click = false;
    remember_press(menu, event);
    menu->press_on_icon = item;
    if (!menu->editing || item < 0) return;
    menu->dragging = item;
    menu->ignore_click = true;
}

static void on_icon_held(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);
    int item = item_of(menu, lv_event_get_current_target_obj(event));

    if (item < 0) return;
    enter_edit(menu);
    menu->dragging = item;
    menu->ignore_click = true;
    remember_press(menu, event);
    menu->press_on_icon = item;
}

static void on_icon_pressing(lv_event_t *event)
{
    follow_or_pan(lv_event_get_user_data(event), event);
}

static void on_icon_released(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);
    if (menu->dragging >= 0 && !menu->panning) drop_item(menu, event);
    else end_pan(menu);
}

static void on_root_pressed(lv_event_t *event)
{
    ar_honeycomb_t *menu = lv_event_get_user_data(event);
    remember_press(menu, event);
}

static void on_root_pressing(lv_event_t *event)
{
    follow_or_pan(lv_event_get_user_data(event), event);
}

static void on_root_released(lv_event_t *event)
{
    end_pan(lv_event_get_user_data(event));
}

static void on_root_deleted(lv_event_t *event)
{
    stop_physics(lv_event_get_user_data(event));
}

static void on_name_clicked(lv_event_t *event)
{
    const ar_honeycomb_t *menu = lv_event_get_user_data(event);
    if (menu->editing || menu->focus < 0 || menu->on_open == NULL) return;
    menu->on_open(menu->focus);
}

static void on_done_clicked(lv_event_t *event)
{
    leave_edit(lv_event_get_user_data(event));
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
    lv_obj_set_overflow_visible(icon, true);
    lv_obj_set_style_transform_pivot_x(icon, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(icon, LV_PCT(50), 0);
    lv_obj_add_event_cb(icon, on_icon_clicked, LV_EVENT_CLICKED, menu);
    lv_obj_add_event_cb(icon, on_icon_pressed, LV_EVENT_PRESSED, menu);
    lv_obj_add_event_cb(icon, on_icon_held, LV_EVENT_LONG_PRESSED, menu);
    lv_obj_add_event_cb(icon, on_icon_pressing, LV_EVENT_PRESSING, menu);
    lv_obj_add_event_cb(icon, on_icon_released, LV_EVENT_RELEASED, menu);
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

static void create_done(ar_honeycomb_t *menu, lv_obj_t *root)
{
    menu->done = ar_ui_pill(root, 112, "Pronto", on_done_clicked, menu);
    lv_obj_align(menu->done, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_hidden(menu->done, true);
}

void ar_honeycomb_create(ar_honeycomb_t *menu, lv_obj_t *root, const ar_honeycomb_item_t *items,
                         int count, void (*on_open)(int index))
{
    place_t places[AR_HONEYCOMB_MAX];

    LV_ASSERT(count > 0 && count <= AR_HONEYCOMB_MAX);
    *menu = (ar_honeycomb_t){
        .items = items,
        .count = count,
        .on_open = on_open,
        .root = root,
        .focus = -1,
        .dragging = -1,
        .press_on_icon = -1,
    };
    lv_obj_set_overflow_visible(root, true);
    lv_obj_set_clickable(root, true);
    lv_obj_add_event_cb(root, on_root_pressed, LV_EVENT_PRESSED, menu);
    lv_obj_add_event_cb(root, on_root_pressing, LV_EVENT_PRESSING, menu);
    lv_obj_add_event_cb(root, on_root_released, LV_EVENT_RELEASED, menu);
    lv_obj_add_event_cb(root, on_root_deleted, LV_EVENT_DELETE, menu);
    if (count <= SMALL_GROUP) place_small_group(places, count);
    else place_rings(places, count);
    for (int i = 0; i < count; i++) {
        menu->slot_x[i] = (int16_t)places[i].x;
        menu->slot_y[i] = (int16_t)places[i].y;
        menu->slot_size[i] = (int16_t)places[i].size;
        menu->item_at_slot[i] = (int8_t)i;
        menu->slot_of[i] = (int8_t)i;
        menu->icons[i] = create_icon(menu, root, &items[i], &places[i]);
    }
    create_name(menu, root);
    create_done(menu, root);
    paint_all(menu);
}

void ar_honeycomb_arrange(ar_honeycomb_t *menu, const int *item_at_slot)
{
    bool seen[AR_HONEYCOMB_MAX] = {false};

    for (int slot = 0; slot < menu->count; slot++) {
        int item = item_at_slot[slot];
        if (item < 0 || item >= menu->count || seen[item]) return;
        seen[item] = true;
    }
    for (int slot = 0; slot < menu->count; slot++) {
        int item = item_at_slot[slot];
        menu->item_at_slot[slot] = (int8_t)item;
        menu->slot_of[item] = (int8_t)slot;
    }
    for (int item = 0; item < menu->count; item++) paint_item(menu, item);
}

void ar_honeycomb_on_arrange(ar_honeycomb_t *menu, void (*callback)(void *user), void *user)
{
    menu->on_arrange = callback;
    menu->arrange_user = user;
}

void ar_honeycomb_on_pull_down(ar_honeycomb_t *menu, void (*callback)(void))
{
    menu->on_pull_down = callback;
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
    int slot;

    if (menu->editing) return;
    if (menu->focus >= 0) {
        lv_obj_remove_state(menu->icons[menu->focus], LV_STATE_FOCUSED);
        lv_obj_set_hidden(menu->name, true);
        slot = menu->slot_of[menu->focus];
    } else {
        slot = detents > 0 ? -1 : 0;
    }
    slot = ((slot + detents) % menu->count + menu->count) % menu->count;
    menu->focus = menu->item_at_slot[slot];
    lv_obj_add_state(menu->icons[menu->focus], LV_STATE_FOCUSED);
    lv_label_set_text(menu->name_label, menu->items[menu->focus].name);
    lv_obj_set_hidden(menu->name, false);
    hide_choice_later(menu);
}
