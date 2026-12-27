#include "life_app.h"

/* The table seen from above: one slice per player, each read from its side.
 *
 *   tap on - or +            one life; hold for ten, and ten more while held
 *   tap on a player          lights the player; the knob changes the life
 *   tap again, or hold it    opens the player
 *   tap on the icons         opens the counters this player has
 *   drag to another player   attack; dragging to the centre attacks everyone
 *   centre                   menu, turned to whose turn it is; hold to pass the turn
 *   pull the centre          menu, turned to that side */

#define CENTER (LIFE_DISPLAY_SIZE / 2)
#define HUB_SIZE 60
#define HUB_DROP 34      /* easier to hit than it looks */
#define SLICE_RADIUS 262 /* past the display even in the middle of a side */
#define GAP 4
#define RIM 6
#define LIFE_RADIUS 98
#define STEP_X 70        /* from the number to its - and + */
#define NOTE_Y 47
#define NOTE_TOP 30
#define NAME_Y -43
#define PAIR_X 87        /* with two per side */
#define PAIR_Y 62
#define PAIR_STEP_X 63
#define TAP_NUMBER 44    /* half of the area that belongs to the number */
#define DRAG_MIN 24
#define HOLD_AMOUNT 10
#define HOLD_AGAIN_MS 600 /* slow enough to stop at the right number */

typedef enum { LOOK_NORMAL, LOOK_LIT, LOOK_OUT } look_t;

typedef struct { int x, y; } spot_t;

/* ---------- geometry, in degrees clockwise from the right ---------- */

static int slice_center(const life_state_t *state, int player)
{
    if (state->players == 4 && state->pairs) return 135 + 90 * player;
    return 90 + 360 / state->players * player;
}

/* Which way the numbers are turned. */
int life_facing(const life_state_t *state, int player)
{
    int center = slice_center(state, player) % 360;

    if (state->players == 4 && state->pairs) return center < 180 ? 0 : 180;
    return (center + 270) % 360;
}

static spot_t along(int angle, int distance)
{
    return (spot_t){distance * lv_trigo_cos((int16_t)(angle % 360)) / LV_TRIGO_SIN_MAX,
                    distance * lv_trigo_sin((int16_t)(angle % 360)) / LV_TRIGO_SIN_MAX};
}

static spot_t life_spot(const life_state_t *state, int player)
{
    spot_t spot = along(slice_center(state, player), LIFE_RADIUS);

    if (state->players == 4 && state->pairs) spot = (spot_t){spot.x < 0 ? -PAIR_X : PAIR_X, spot.y < 0 ? -PAIR_Y : PAIR_Y};
    return spot;
}

/* right and down are what they mean to the person reading. */
static spot_t beside(spot_t from, int face, int right, int down)
{
    spot_t x = along(face, right);
    spot_t y = along(face + 90, down);
    return (spot_t){from.x + x.x + y.x, from.y + x.y + y.y};
}

static int player_at(const life_state_t *state, spot_t point)
{
    int best = 0;
    int best_reach = INT32_MIN;

    for (int i = 0; i < state->players; i++) {
        spot_t center = along(slice_center(state, i), 100);
        int reach = point.x * center.x + point.y * center.y;
        if (reach > best_reach) {
            best_reach = reach;
            best = i;
        }
    }
    return best;
}

/* ---------- drawing ---------- */

static lv_color_t look_color(const life_app_t *app, int player, look_t look)
{
    if (look == LOOK_OUT) return lv_color_hex(AR_COLOR_TRACK);
    return lv_color_mix(life_seat_color(app, player), lv_color_black(), look == LOOK_LIT ? LV_OPA_COVER : LV_OPA_70);
}

static lv_point_precise_t on_display(const lv_area_t *area, spot_t spot)
{
    return (lv_point_precise_t){area->x1 + CENTER + spot.x, area->y1 + CENTER + spot.y};
}

static void on_draw(lv_event_t *event)
{
    const life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    const life_state_t *now = &app->game.now;
    lv_layer_t *layer = lv_event_get_layer(event);
    int width = 360 / now->players;
    int parts = (width + 89) / 90;
    lv_draw_triangle_dsc_t slice;
    lv_draw_line_dsc_t edge;
    lv_area_t area;

    lv_obj_get_coords(app->table, &area);
    lv_draw_triangle_dsc_init(&slice);
    lv_draw_line_dsc_init(&edge);
    edge.color = lv_color_black();
    edge.width = GAP;
    for (int i = 0; i < now->players; i++) {
        int from = slice_center(now, i) - width / 2;
        slice.color = look_color(app, i, app->seat_look[i]);
        for (int part = 0; part < parts; part++) {
            /* One degree over the next part, so that no line shows between them. */
            int over = part + 1 < parts ? 1 : 0;
            slice.p[0] = on_display(&area, (spot_t){0, 0});
            slice.p[1] = on_display(&area, along(from + 360 + width * part / parts, SLICE_RADIUS));
            slice.p[2] = on_display(&area, along(from + 360 + width * (part + 1) / parts + over, SLICE_RADIUS));
            lv_draw_triangle(layer, &slice);
        }
    }
    for (int i = 0; i < now->players; i++) {
        edge.p1 = on_display(&area, (spot_t){0, 0});
        edge.p2 = on_display(&area, along(slice_center(now, i) + 360 - width / 2, SLICE_RADIUS));
        lv_draw_line(layer, &edge);
    }
    /* The lit ones also have a white rim. */
    lv_draw_arc_dsc_t rim;
    lv_draw_arc_dsc_init(&rim);
    rim.color = lv_color_white();
    rim.width = RIM;
    rim.radius = CENTER;
    rim.center = (lv_point_t){area.x1 + CENTER, area.y1 + CENTER};
    for (int i = 0; i < now->players; i++) {
        if (app->seat_look[i] != LOOK_LIT) continue;
        rim.start_angle = (slice_center(now, i) + 360 - width / 2 + 1) % 360;
        rim.end_angle = (slice_center(now, i) + width / 2 - 1) % 360;
        lv_draw_arc(layer, &rim);
    }
}

void life_table_refresh(life_app_t *app)
{
    const life_state_t *now = &app->game.now;
    int lit = app->player;

    if (app->spin_left > 0) lit = (now->first_player + now->players * app->spin_left - app->spin_left) % now->players;
    for (int i = 0; i < now->players; i++) {
        bool out = life_outcome(now, i) != LIFE_ALIVE;
        bool target = app->drag_to == i || (app->drag_to == LIFE_PLAYERS_MAX && i != app->player);
        look_t look = target || (i == lit && !out) ? LOOK_LIT : out ? LOOK_OUT : LOOK_NORMAL;
        int change = life_move_change(app, i);
        char text[8];

        if (look != app->seat_look[i]) {
            app->seat_look[i] = (uint8_t)look;
            lv_obj_set_style_text_color(app->seat_life[i], lv_color_hex(look == LOOK_OUT ? AR_COLOR_DISABLED : AR_COLOR_TEXT), 0);
            lv_obj_invalidate(app->table);
        }
        life_set_number(app->seat_life[i], now->life[i]);
        lv_snprintf(text, sizeof(text), "%+d", change);
        if (change != 0) life_show_words(app->seat_note[i], text, &ar_font_32);
        else if (app->begins_left_ms > 0 && i == now->first_player) life_show_words(app->seat_note[i], "Começa", &ar_font_16);
        else if (out) life_show_words(app->seat_note[i], "Derrotado", &ar_font_16);
        else life_show_marks(app, app->seat_note[i], i, 2);
    }
    life_set_number(app->hub_turn, now->turn);
    lv_obj_set_style_border_color(app->hub, life_text_color(app, now->turn_player), 0);
}

/* ---------- touch ---------- */

static spot_t touched(void)
{
    lv_point_t point = {CENTER, CENTER};
    lv_indev_t *indev = lv_indev_active();

    if (indev != NULL) lv_indev_get_point(indev, &point);
    return (spot_t){point.x - CENTER, point.y - CENTER};
}

typedef enum { ON_PLAYER, ON_MARKS, ON_MINUS, ON_PLUS } place_t;

static place_t place_at(const life_state_t *now, int player, spot_t point)
{
    spot_t number = life_spot(now, player);
    spot_t right = along(life_facing(now, player), 100);
    int side = ((point.x - number.x) * right.x + (point.y - number.y) * right.y) / 100;
    spot_t below = along(life_facing(now, player) + 90, 100);
    int down = ((point.x - number.x) * below.x + (point.y - number.y) * below.y) / 100;
    life_what_t mark;

    if (down > NOTE_TOP && life_marks(now, player, &mark, 1) > 0) return ON_MARKS;
    if (side < -TAP_NUMBER) return ON_MINUS;
    if (side > TAP_NUMBER) return ON_PLUS;
    return ON_PLAYER;
}

static void on_tap(ar_app_context_t *context, spot_t point)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    int player = player_at(now, point);
    place_t place = place_at(now, player, point);
    bool was_lit = app->player == player;

    app->player = player;
    if (place == ON_MARKS) life_open_page(context, PAGE_MARKS);
    else if (place == ON_MINUS) life_turn_value(context, LIFE_TOTAL, -1);
    else if (place == ON_PLUS) life_turn_value(context, LIFE_TOTAL, 1);
    else if (was_lit) life_open_page(context, PAGE_PLAYER);
    else life_table_refresh(app);
}

static void on_hold(ar_app_context_t *context, spot_t point)
{
    life_app_t *app = ar_app_data(context);
    place_t place;

    app->player = player_at(&app->game.now, point);
    place = place_at(&app->game.now, app->player, point);
    if (place == ON_MINUS || place == ON_PLUS) {
        app->hold_amount = place == ON_PLUS ? HOLD_AMOUNT : -HOLD_AMOUNT;
        app->hold_at = lv_tick_get();
        life_turn_value(context, LIFE_TOTAL, app->hold_amount);
        return;
    }
    lv_indev_wait_release(lv_indev_active());
    life_open_page(context, PAGE_PLAYER);
}

static void follow_drag(life_app_t *app, spot_t point)
{
    const life_state_t *now = &app->game.now;
    spot_t start = {app->pressed_at.x, app->pressed_at.y};
    int dx = point.x - start.x;
    int dy = point.y - start.y;

    if (!app->dragging && dx * dx + dy * dy < DRAG_MIN * DRAG_MIN) return;
    app->dragging = true;
    app->player = player_at(now, start);
    app->drag_to = player_at(now, point);
    if (point.x * point.x + point.y * point.y < HUB_DROP * HUB_DROP) app->drag_to = LIFE_PLAYERS_MAX;
    else if (app->drag_to == app->player) app->drag_to = LIFE_NOBODY;
    life_table_refresh(app);
}

static void start_attack(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;

    app->attack_from = app->player;
    app->attack_targets = 0;
    for (int i = 0; i < now->players; i++) {
        bool everyone = app->drag_to == LIFE_PLAYERS_MAX && life_outcome(now, i) == LIFE_ALIVE;
        if (i != app->player && (everyone || i == app->drag_to)) app->attack_targets |= 1u << i;
    }
    app->drag_to = LIFE_NOBODY;
    if (app->attack_targets != 0) life_open_page(context, PAGE_ATTACK);
    else life_table_refresh(app);
}

static void on_touch(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    spot_t point = touched();

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        app->spin_left = 0;
        app->pressed_at = (lv_point_t){point.x, point.y};
        app->dragging = false;
        app->drag_to = LIFE_NOBODY;
        app->hold_amount = 0;
        break;
    case LV_EVENT_PRESSING:
        /* A finger that slips while holding does not attack. */
        if (app->hold_amount == 0) follow_drag(app, point);
        break;
    case LV_EVENT_LONG_PRESSED:
        if (!app->dragging) on_hold(context, point);
        break;
    case LV_EVENT_LONG_PRESSED_REPEAT:
        if (app->hold_amount == 0 || lv_tick_elaps(app->hold_at) < HOLD_AGAIN_MS) break;
        app->hold_at = lv_tick_get();
        life_turn_value(context, LIFE_TOTAL, app->hold_amount);
        break;
    case LV_EVENT_RELEASED:
        if (app->dragging && app->drag_to != LIFE_NOBODY) start_attack(context);
        break;
    case LV_EVENT_PRESS_LOST:
        app->drag_to = LIFE_NOBODY;
        life_table_refresh(app);
        break;
    case LV_EVENT_SHORT_CLICKED:
        if (!app->dragging) on_tap(context, point);
        break;
    default: break;
    }
}

/* Nobody can tell who taps the centre, but pulling it says from which side. */
static void on_hub(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    spot_t point = touched();
    bool pulled = point.x * point.x + point.y * point.y > HUB_DROP * HUB_DROP;
    int side = pulled ? player_at(&app->game.now, point) : LIFE_NOBODY;

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        app->spin_left = 0;
        app->hub_held = false;
        break;
    case LV_EVENT_PRESSING:
        if (app->hub_held || app->drag_to == side) break;
        app->drag_to = side;
        life_table_refresh(app);
        break;
    case LV_EVENT_LONG_PRESSED:
        if (pulled) break;
        app->hub_held = true;
        app->move_left_ms = 0;
        app->begins_left_ms = 0;
        life_begin_move(&app->game);
        life_pass_turn(&app->game);
        life_save(context);
        life_table_refresh(app);
        break;
    case LV_EVENT_RELEASED:
        app->drag_to = LIFE_NOBODY;
        if (app->hub_held) break;
        app->menu_player = pulled ? side : app->game.now.turn_player;
        life_open_page(context, PAGE_MENU);
        break;
    case LV_EVENT_PRESS_LOST:
        app->drag_to = LIFE_NOBODY;
        life_table_refresh(app);
        break;
    default: break;
    }
}

/* ---------- building ---------- */

static lv_obj_t *add_label(lv_obj_t *box, const char *text, const lv_font_t *font, spot_t spot, int face)
{
    lv_obj_t *label = ar_ui_label(box, text, font, AR_COLOR_TEXT);

    lv_obj_align(label, LV_ALIGN_CENTER, spot.x, spot.y);
    if (face != 0) {
        lv_obj_set_style_transform_pivot_x(label, lv_pct(50), 0);
        lv_obj_set_style_transform_pivot_y(label, lv_pct(50), 0);
        lv_obj_set_style_transform_rotation(label, face * 10, 0);
    }
    return label;
}

void life_table_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;

    app->drag_to = LIFE_NOBODY;
    app->dragging = false;
    app->table = ar_ui_box(box, LIFE_DISPLAY_SIZE, LIFE_DISPLAY_SIZE);
    lv_obj_set_clickable(app->table, true);
    lv_obj_add_event_cb(app->table, on_draw, LV_EVENT_DRAW_MAIN, context);
    lv_obj_add_event_cb(app->table, on_touch, LV_EVENT_ALL, context);
    for (int i = 0; i < now->players; i++) {
        int face = life_facing(now, i);
        spot_t number = life_spot(now, i);
        /* With two per side, the middle of the note follows the round edge. */
        int step = now->players == 4 && now->pairs ? PAIR_STEP_X : STEP_X;
        int inwards = now->players == 4 && now->pairs ? (number.x < 0) == (face == 0) ? 14 : -14 : 0;
        app->seat_look[i] = LOOK_NORMAL;
        app->seat_life[i] = add_label(app->table, "", &ar_font_72, number, face);
        app->seat_note[i] = add_label(app->table, "", &ar_font_16, beside(number, face, inwards, NOTE_Y), face);
        add_label(app->table, life_seat_short(app, i), &ar_font_16, beside(number, face, inwards, NAME_Y), face);
        lv_obj_set_style_opa(add_label(app->table, "-", &ar_font_32, beside(number, face, -step, 0), face), LV_OPA_70, 0);
        lv_obj_set_style_opa(add_label(app->table, "+", &ar_font_32, beside(number, face, step, 0), face), LV_OPA_70, 0);
    }
    app->hub = ar_ui_circle(app->table, HUB_SIZE, AR_COLOR_BACKGROUND);
    lv_obj_center(app->hub);
    lv_obj_set_style_border_width(app->hub, 5, 0);
    lv_obj_set_clickable(app->hub, true);
    lv_obj_add_event_cb(app->hub, on_hub, LV_EVENT_ALL, context);
    app->hub_turn = ar_ui_label(app->hub, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_center(app->hub_turn);
}

/* ---------- how four people sit ---------- */

#define SEATING_WIDTH 140
#define SEATING_HEIGHT 184
#define SEATING_RADIUS 60
#define SEATING_NUMBER 38   /* from the centre of the picture */
#define SEATING_MIDDLE_Y (SEATING_WIDTH / 2)

static life_state_t seating(int pairs)
{
    return (life_state_t){.players = 4, .pairs = (uint8_t)pairs};
}

static void on_draw_seating(lv_event_t *event)
{
    const life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    int pairs = life_index_of(event);
    const life_state_t state = seating(pairs);
    lv_draw_arc_dsc_t arc;
    lv_area_t area;

    lv_obj_get_coords(lv_event_get_current_target(event), &area);
    lv_draw_arc_dsc_init(&arc);
    arc.center = (lv_point_t){area.x1 + SEATING_WIDTH / 2, area.y1 + SEATING_MIDDLE_Y};
    arc.radius = arc.width = SEATING_RADIUS;
    for (int i = 0; i < state.players; i++) {
        arc.color = life_seat_color(app, i);
        arc.start_angle = (slice_center(&state, i) + 720 - 43 - app->seating_turned) % 360;
        arc.end_angle = (slice_center(&state, i) + 360 + 43 - app->seating_turned) % 360;
        lv_draw_arc(lv_event_get_layer(event), &arc);
    }
    if (app->game.now.pairs != pairs) return;
    /* The one in use. */
    arc.color = lv_color_white();
    arc.radius = SEATING_WIDTH / 2 - 1;
    arc.width = 4;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(lv_event_get_layer(event), &arc);
}

void life_seating_build(ar_app_context_t *context, lv_obj_t *box, int turned, lv_event_cb_t on_chosen)
{
    life_app_t *app = ar_app_data(context);
    static const char *const names[] = {"Um em\ncada ponta", "Dois de\ncada lado"};
    static const char *const numbers[LIFE_PLAYERS_MAX] = {"1", "2", "3", "4"};

    app->seating_turned = turned;
    ar_ui_title(box, "Lugares na mesa");
    for (int pairs = 0; pairs < 2; pairs++) {
        const life_state_t state = seating(pairs);
        lv_obj_t *choice = ar_ui_box(box, SEATING_WIDTH, SEATING_HEIGHT);
        lv_obj_set_user_data(choice, (void *)(intptr_t)pairs);
        lv_obj_align(choice, LV_ALIGN_CENTER, pairs ? 74 : -74, 2);
        lv_obj_set_clickable(choice, true);
        lv_obj_add_event_cb(choice, on_draw_seating, LV_EVENT_DRAW_MAIN, context);
        lv_obj_add_event_cb(choice, on_chosen, LV_EVENT_CLICKED, context);
        for (int i = 0; i < state.players; i++) {
            /* Turned as in the game: it shows from where each one reads. */
            spot_t spot = along(slice_center(&state, i) + 360 - turned, SEATING_NUMBER);
            spot.y += SEATING_MIDDLE_Y - SEATING_HEIGHT / 2;
            add_label(choice, numbers[i], &ar_font_22, spot, (life_facing(&state, i) + 360 - turned) % 360);
        }
        lv_obj_t *name = ar_ui_label(choice, names[pairs], &ar_font_16, AR_COLOR_TEXT);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, 0);
    }
}
