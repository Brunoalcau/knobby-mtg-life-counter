#include "life_app.h"

/* The table seen from above: one slice per player, each read from its side.
 *
 *   tap on - or +            one life; hold for ten, and ten more while held
 *   tap on a player          lights the player; the knob changes the life
 *   hold the number          opens the player; a tap never does, since one that
 *                            misses the + would leave the table
 *   tap on the icons         opens the counters this player has; hold one to correct only it
 *   tap on a player          right after the draw: that one begins instead
 *   tap on what changed      takes that move back
 *   drag the crown or gate   gives it to the player where it is dropped
 *   drag to another player   attack; dragging to the centre attacks everyone
 *   tap on the centre        passes the turn, or goes on when the clock is paused; hold it for the menu, turned to whose turn it is
 *   arrow at the edge        menu, turned to that player
 *   pull the centre          the same */

#define CENTER (LIFE_DISPLAY_SIZE / 2)
#define HUB_SIZE 76
#define HUB_DROP 44      /* easier to hit than it looks */
#define SLICE_RADIUS 262 /* past the display even in the middle of a side */
#define GAP 4
#define RIM 6
#define LIFE_RADIUS 106
#define STEP_X 58        /* from the number to its - and + */
#define NUMBER_Y 4       /* a little lower, away from the name */
#define NOTE_Y 39
#define NOTE_TOP 25
#define NAME_Y -34
#define PAIR_X 87        /* with two per side */
#define PAIR_Y 66
#define PAIR_STEP_X 54
#define ARROW_RADIUS 167
#define ARROW_PAIR_Y 22  /* with two per side, between the name and the + */
#define ARROW_REACH 30   /* a finger this near means the arrow */
#define ARROW_CORNER 37  /* degrees to the left of who reads, when its place is taken */
#define ARROW_CORNER_REACH 26
#define ARROW_CORNER_FROM 148  /* nearer to the centre is the "-", often tapped fast */
#define MARKS_END 156    /* what is nearer to the centre belongs to the marks */
#define TAP_NUMBER 30    /* half of the area that belongs to the number */
#define TAP_AROUND 8     /* a finger this near to the marks still hits them */
#define DRAG_MIN 24
#define DRAG_WIDTH 8
#define HELD_GAP 15      /* from the name to the crown and to the gate */
#define HELD_REACH 22
#define HOLD_AMOUNT 10
#define HOLD_AGAIN_MS 600 /* slow enough to stop at the right number */

typedef enum { LOOK_NORMAL, LOOK_LIT, LOOK_OUT } look_t;

typedef struct { int x, y; } spot_t;

/* ---------- geometry, in degrees clockwise from the right ---------- */

static int slice_center(life_places_t places, int player)
{
    int place = (player + places.turned) % places.players;

    if (places.players == 4 && places.pairs) return 135 + 90 * place;
    return 90 + 360 / places.players * place;
}

/* Which way the numbers are turned. */
int life_facing(life_places_t places, int player)
{
    int center = slice_center(places, player) % 360;

    if (places.players == 4 && places.pairs) return center < 180 ? 0 : 180;
    return (center + 270) % 360;
}

life_places_t life_places(const life_app_t *app)
{
    const life_state_t *now = &app->game.now;
    return (life_places_t){.players = now->players, .pairs = now->pairs, .turned = app->seats_turned};
}

static int whole_turn(int angle) { return (angle % 360 + 360) % 360; }

static spot_t along(int angle, int distance)
{
    return (spot_t){distance * lv_trigo_cos((int16_t)(angle % 360)) / LV_TRIGO_SIN_MAX,
                    distance * lv_trigo_sin((int16_t)(angle % 360)) / LV_TRIGO_SIN_MAX};
}

static spot_t life_spot(life_places_t places, int player)
{
    spot_t spot = along(slice_center(places, player), LIFE_RADIUS);

    if (places.players == 4 && places.pairs) spot = (spot_t){spot.x < 0 ? -PAIR_X : PAIR_X, spot.y < 0 ? -PAIR_Y : PAIR_Y};
    return spot;
}

/* right and down are what they mean to the person reading. */
static spot_t beside(spot_t from, int face, int right, int down)
{
    spot_t x = along(face, right);
    spot_t y = along(face + 90, down);
    return (spot_t){from.x + x.x + y.x, from.y + x.y + y.y};
}

/* With two per side, the middle of the note follows the round edge. */
static int note_inwards(life_places_t places, int player)
{
    if (places.players != 4 || !places.pairs) return 0;
    return (life_spot(places, player).x < 0) == (life_facing(places, player) == 0) ? 14 : -14;
}

static int arrow_angle(const life_app_t *app, int player)
{
    return slice_center(life_places(app), player) + (app->seat_corner[player] ? ARROW_CORNER : 0);
}

static spot_t arrow_spot(const life_app_t *app, int player)
{
    const life_places_t places = life_places(app);
    spot_t number = life_spot(places, player);

    if (places.players != 4 || !places.pairs) return along(arrow_angle(app, player), ARROW_RADIUS);
    return (spot_t){number.x < 0 ? -ARROW_RADIUS : ARROW_RADIUS, number.y < 0 ? -ARROW_PAIR_Y : ARROW_PAIR_Y};
}

/* The two that only one player can hold: one on each side of the name. */
static const struct { life_what_t what; const char *icon; uint32_t color; } held[2] = {
    {LIFE_MONARCH, AR_ICON_CROWN, AR_COLOR_YELLOW},
    {LIFE_INITIATIVE, AR_ICON_GATE, 0x4FC3F7},
};

static spot_t held_spot(const life_app_t *app, int player, int which)
{
    const life_places_t places = life_places(app);
    lv_point_t name;

    lv_text_get_size(&name, life_seat_short(app, player), &ar_font_16, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int away = name.x / 2 + HELD_GAP;
    return beside(life_spot(places, player), life_facing(places, player),
                  note_inwards(places, player) + (which == 0 ? -away : away), NAME_Y);
}

/* What this player has under the finger, or LIFE_TOTAL. */
static life_what_t held_at(const life_app_t *app, int player, spot_t point)
{
    for (int i = 0; i < 2; i++) {
        spot_t spot = held_spot(app, player, i);
        int dx = point.x - spot.x, dy = point.y - spot.y;
        if (life_get(&app->game.now, player, held[i].what) && dx * dx + dy * dy < HELD_REACH * HELD_REACH) return held[i].what;
    }
    return LIFE_TOTAL;
}

static int player_at(life_places_t places, spot_t point)
{
    int best = 0;
    int best_reach = INT32_MIN;

    for (int i = 0; i < places.players; i++) {
        spot_t center = along(slice_center(places, i), 100);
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
    const life_places_t places = life_places(app);
    lv_layer_t *layer = lv_event_get_layer(event);
    int width = 360 / places.players;
    int parts = (width + 89) / 90;
    lv_draw_triangle_dsc_t slice;
    lv_draw_line_dsc_t edge;
    lv_area_t area;

    lv_obj_get_coords(app->table, &area);
    lv_draw_triangle_dsc_init(&slice);
    lv_draw_line_dsc_init(&edge);
    edge.color = lv_color_black();
    edge.width = GAP;
    for (int i = 0; i < places.players; i++) {
        int from = slice_center(places, i) - width / 2;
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
    for (int i = 0; i < places.players; i++) {
        edge.p1 = on_display(&area, (spot_t){0, 0});
        edge.p2 = on_display(&area, along(slice_center(places, i) + 360 - width / 2, SLICE_RADIUS));
        lv_draw_line(layer, &edge);
    }
    edge.color = lv_color_white();
    edge.opa = LV_OPA_80;
    edge.width = 3;
    edge.round_start = edge.round_end = true;
    for (int i = 0; i < places.players; i++) {
        spot_t arrow = arrow_spot(app, i);
        int face = life_facing(places, i) + (app->seat_corner[i] ? ARROW_CORNER : 0);
        for (int side = -1; side <= 1; side += 2) {
            edge.p1 = on_display(&area, beside(arrow, face, 0, -5));
            edge.p2 = on_display(&area, beside(arrow, face, side * 9, 4));
            lv_draw_line(layer, &edge);
        }
    }
    /* The lit ones also have a white rim. */
    lv_draw_arc_dsc_t rim;
    lv_draw_arc_dsc_init(&rim);
    rim.color = lv_color_white();
    rim.width = RIM;
    rim.radius = CENTER;
    rim.center = (lv_point_t){area.x1 + CENTER, area.y1 + CENTER};
    for (int i = 0; i < places.players; i++) {
        if (app->seat_look[i] != LOOK_LIT) continue;
        rim.start_angle = (slice_center(places, i) + 360 - width / 2 + 1) % 360;
        rim.end_angle = (slice_center(places, i) + width / 2 - 1) % 360;
        lv_draw_arc(layer, &rim);
    }
}

/* What changed is also the button that takes it back. */
static void show_undo(lv_obj_t *label, const char *text)
{
    life_show_words(label, text, &ar_icons_16);
    lv_obj_set_style_bg_color(label, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_80, 0);
    lv_obj_set_style_radius(label, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(label, 12, 0);
    lv_obj_set_style_pad_ver(label, 5, 0);
}

void life_table_refresh(life_app_t *app)
{
    const life_state_t *now = &app->game.now;
    int lit = app->player;

    if (app->begins_left_ms > 0 && lit == LIFE_NOBODY) lit = now->first_player;
    if (app->spin_left > 0) lit = (now->first_player + now->players * app->spin_left - app->spin_left) % now->players;
    for (int i = 0; i < now->players; i++) {
        bool out = life_outcome(now, i) != LIFE_ALIVE;
        bool target = app->drag_to == i || (app->drag_to == LIFE_PLAYERS_MAX && i != app->player);
        look_t look = target || (i == lit && !out) ? LOOK_LIT : out ? LOOK_OUT : LOOK_NORMAL;
        int change = life_move_change(app, i);
        char text[16];

        if (look != app->seat_look[i]) {
            app->seat_look[i] = (uint8_t)look;
            lv_obj_set_style_text_color(app->seat_life[i], lv_color_hex(look == LOOK_OUT ? AR_COLOR_DISABLED : AR_COLOR_TEXT), 0);
            lv_obj_invalidate(app->table);
        }
        life_what_t mark;
        /* With two per side the arrow has a place of its own. */
        bool corner = !(now->players == 4 && now->pairs) && (change != 0 || life_shown_marks(app, i, &mark, 1) > 0);
        if (corner != app->seat_corner[i]) {
            app->seat_corner[i] = corner;
            lv_obj_invalidate(app->table);
        }
        life_set_number(app->seat_life[i], now->life[i]);
        lv_snprintf(text, sizeof(text), AR_ICON_UNDO " %+d", change);
        if (change != 0) show_undo(app->seat_note[i], text);
        else if (app->begins_left_ms > 0 && i == now->first_player) life_show_words(app->seat_note[i], "Começa", &ar_font_16);
        else if (app->begins_left_ms > 0) life_show_words(app->seat_note[i], "Eu começo", &ar_font_16);
        else if (app->passed_left_ms > 0 && i == now->turn_player) life_show_words(app->seat_note[i], "Sua vez", &ar_font_16);
        else if (out) life_show_words(app->seat_note[i], "Derrotado", &ar_font_16);
        else if (life_winner(now) == i) life_show_words(app->seat_note[i], "Venceu", &ar_font_16);
        else life_show_marks(app, app->seat_note[i], i, 2);
        for (int which = 0; which < 2; which++) {
            bool has = life_get(now, i, held[which].what) && app->carried != held[which].what;
            lv_obj_set_hidden(app->seat_held[i][which], !has);
        }
    }
    char turn[12];
    if (app->paused) lv_snprintf(turn, sizeof(turn), AR_ICON_PLAY);
    else lv_snprintf(turn, sizeof(turn), "%d " AR_ICON_NEXT, now->turn);
    life_set_text(app->hub_turn, turn);
    life_table_refresh_clock(app);
    lv_obj_set_style_border_color(app->hub, life_text_color(app, now->turn_player), 0);
}

void life_table_refresh_clock(life_app_t *app)
{
    char text[12];

    lv_obj_set_style_text_color(app->hub_clock, lv_color_hex(life_clock_show(app, text, sizeof(text))), 0);
    life_set_text(app->hub_clock, text);
}

/* ---------- touch ---------- */

static spot_t touched(void)
{
    lv_point_t point = {CENTER, CENTER};
    lv_indev_t *indev = lv_indev_active();

    if (indev != NULL) lv_indev_get_point(indev, &point);
    return (spot_t){point.x - CENTER, point.y - CENTER};
}

typedef enum { ON_PLAYER, ON_CHANGE, ON_MARKS, ON_MINUS, ON_PLUS, ON_ARROW } place_t;

static place_t place_at(const life_app_t *app, int player, spot_t point)
{
    const life_places_t places = life_places(app);
    spot_t number = life_spot(places, player);
    spot_t arrow = arrow_spot(app, player);
    spot_t right = along(life_facing(places, player), 100);
    int side = ((point.x - number.x) * right.x + (point.y - number.y) * right.y) / 100;
    spot_t below = along(life_facing(places, player) + 90, 100);
    int down = ((point.x - number.x) * below.x + (point.y - number.y) * below.y) / 100;
    int dx = point.x - arrow.x, dy = point.y - arrow.y;
    int away = point.x * point.x + point.y * point.y;
    bool at_edge = away >= MARKS_END * MARKS_END;
    bool corner = app->seat_corner[player];
    int arrow_reach = corner ? ARROW_CORNER_REACH : ARROW_REACH;
    bool on_arrow = dx * dx + dy * dy < arrow_reach * arrow_reach && (!corner || away >= ARROW_CORNER_FROM * ARROW_CORNER_FROM);
    life_what_t mark;
    /* What is beside the marks belongs to - and +. */
    int reach = LV_MAX(lv_obj_get_width(app->seat_note[player]) / 2 + TAP_AROUND, TAP_NUMBER);
    bool on_note = down > NOTE_TOP && LV_ABS(side - note_inwards(places, player)) < reach;
    bool on_marks = on_note && life_shown_marks(app, player, &mark, 1) > 0;

    if (on_note && life_move_change(app, player) != 0) return ON_CHANGE;
    if (on_note && !at_edge && app->begins_left_ms > 0) return ON_PLAYER;
    if (on_marks && !at_edge) return ON_MARKS;
    if (on_arrow) return ON_ARROW;
    if (on_marks) return ON_MARKS;
    if (held_at(app, player, point) != LIFE_TOTAL) return ON_PLAYER;
    if (side < -TAP_NUMBER) return ON_MINUS;
    if (side > TAP_NUMBER) return ON_PLUS;
    return ON_PLAYER;
}

/* Which of the two marks on the table is under the finger. */
static life_what_t mark_at(const life_app_t *app, int player, spot_t point)
{
    const life_places_t places = life_places(app);
    spot_t number = life_spot(places, player);
    spot_t right = along(life_facing(places, player), 100);
    int side = ((point.x - number.x) * right.x + (point.y - number.y) * right.y) / 100 - note_inwards(places, player);
    life_what_t marks[2];
    int count = life_shown_marks(app, player, marks, 2);

    return marks[count > 1 && side > 0 ? 1 : 0];
}

static void on_tap(ar_app_context_t *context, spot_t point)
{
    life_app_t *app = ar_app_data(context);
    int player = player_at(life_places(app), point);
    place_t place = place_at(app, player, point);

    if (app->begins_left_ms > 0 && place == ON_PLAYER) {
        life_state_t *now = &app->game.now;
        app->player = player;
        now->first_player = now->turn_player = (uint8_t)player;
        app->begins_left_ms = LIFE_BEGINS_MS;
        life_clock_restart(app);
        life_save(context);
        life_table_refresh(app);
        return;
    }
    if (place == ON_CHANGE) {
        life_undo_move(context);
        life_table_refresh(app);
        return;
    }
    if (place == ON_ARROW) {
        app->menu_player = player;
        life_open_page(context, PAGE_MENU);
        return;
    }
    app->player = player;
    if (place == ON_MARKS) life_open_page(context, PAGE_MARKS);
    else if (place == ON_MINUS) life_turn_value(context, LIFE_TOTAL, -1);
    else if (place == ON_PLUS) life_turn_value(context, LIFE_TOTAL, 1);
    else life_table_refresh(app);
}

static void on_hold(ar_app_context_t *context, spot_t point)
{
    life_app_t *app = ar_app_data(context);
    place_t place;

    app->player = player_at(life_places(app), point);
    place = place_at(app, app->player, point);
    if (place == ON_MINUS || place == ON_PLUS) {
        app->hold_amount = place == ON_PLUS ? HOLD_AMOUNT : -HOLD_AMOUNT;
        app->hold_at = lv_tick_get();
        life_turn_value(context, LIFE_TOTAL, app->hold_amount);
        return;
    }
    lv_indev_wait_release(lv_indev_active());
    if (place == ON_MARKS) {
        app->adjusted = mark_at(app, app->player, point);
        life_open_page(context, PAGE_ADJUST);
        return;
    }
    life_open_page(context, PAGE_PLAYER);
}

static void show_drag(life_app_t *app, spot_t from, spot_t to)
{
    int left = LV_MIN(from.x, to.x), top = LV_MIN(from.y, to.y);

    /* As small as the line, so that little is drawn again. */
    app->drag_ends[0] = (lv_point_precise_t){from.x - left + DRAG_WIDTH, from.y - top + DRAG_WIDTH};
    app->drag_ends[1] = (lv_point_precise_t){to.x - left + DRAG_WIDTH, to.y - top + DRAG_WIDTH};
    lv_obj_set_pos(app->drag_line, CENTER + left - DRAG_WIDTH, CENTER + top - DRAG_WIDTH);
    lv_obj_set_size(app->drag_line, LV_ABS(to.x - from.x) + 2 * DRAG_WIDTH, LV_ABS(to.y - from.y) + 2 * DRAG_WIDTH);
    lv_line_set_points(app->drag_line, app->drag_ends, 2);
    lv_obj_set_hidden(app->drag_line, false);
}

static void follow_drag(life_app_t *app, spot_t point)
{
    const life_places_t places = life_places(app);
    spot_t start = {app->pressed_at.x, app->pressed_at.y};
    int dx = point.x - start.x;
    int dy = point.y - start.y;

    if (!app->dragging && dx * dx + dy * dy < DRAG_MIN * DRAG_MIN) return;
    if (!app->dragging) {
        app->player = player_at(places, start);
        app->carried = held_at(app, app->player, start);
        for (int i = 0; i < 2; i++) {
            if (held[i].what != app->carried) continue;
            lv_label_set_text(app->carried_icon, held[i].icon);
            lv_obj_set_style_text_color(app->carried_icon, lv_color_hex(held[i].color), 0);
            lv_obj_set_hidden(app->carried_icon, false);
        }
    }
    app->dragging = true;
    app->drag_to = player_at(places, point);
    if (app->carried != LIFE_TOTAL) {
        lv_obj_align(app->carried_icon, LV_ALIGN_CENTER, point.x, point.y);
        if (app->drag_to == app->player) app->drag_to = LIFE_NOBODY;
        life_table_refresh(app);
        return;
    }
    if (point.x * point.x + point.y * point.y < HUB_DROP * HUB_DROP) app->drag_to = LIFE_PLAYERS_MAX;
    else if (app->drag_to == app->player) app->drag_to = LIFE_NOBODY;
    show_drag(app, start, point);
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
    lv_obj_set_hidden(app->drag_line, true);
    if (app->attack_targets != 0) life_open_page(context, PAGE_ATTACK);
    else life_table_refresh(app);
}

static void drop_carried(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_what_t what = app->carried;
    int to = app->drag_to;

    app->carried = LIFE_TOTAL;
    app->drag_to = LIFE_NOBODY;
    lv_obj_set_hidden(app->carried_icon, true);
    lv_obj_set_hidden(app->drag_line, true);
    if (to != LIFE_NOBODY && what != LIFE_TOTAL) {
        app->player = to;
        life_change(context, to, what, 1);
        ar_app_sound(1200, 40);
    }
    life_table_refresh(app);
}

static void on_touch(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    spot_t point = touched();

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        /* This touch only ends the draw of who begins. */
        app->hub_done = app->spin_left > 0;
        if (app->hub_done) app->begins_left_ms = LIFE_BEGINS_MS;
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
        if (app->dragging && app->carried != LIFE_TOTAL) drop_carried(context);
        else if (app->dragging) start_attack(context);
        break;
    case LV_EVENT_PRESS_LOST:
        app->drag_to = LIFE_NOBODY;
        drop_carried(context);
        break;
    case LV_EVENT_SHORT_CLICKED:
        if (app->hub_done) life_table_refresh(app);
        else if (!app->dragging) on_tap(context, point);
        break;
    default: break;
    }
}

static void pass_from_hub(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    if (app->paused) app->paused = false;
    else life_apply_pass(context);
    app->passed_left_ms = LIFE_MOVE_MS;
    life_table_refresh(app);
}

/* Nobody can tell who holds the centre, but pulling it says from which side. */
static void on_hub(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    spot_t point = touched();
    bool pulled = point.x * point.x + point.y * point.y > HUB_DROP * HUB_DROP;
    int side = pulled ? player_at(life_places(app), point) : LIFE_NOBODY;

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        /* This touch only ends the draw of who begins. */
        app->hub_done = app->spin_left > 0;
        if (app->hub_done) app->begins_left_ms = LIFE_BEGINS_MS;
        app->spin_left = 0;
        break;
    case LV_EVENT_PRESSING:
        if (app->hub_done || app->drag_to == side) break;
        app->drag_to = side;
        life_table_refresh(app);
        break;
    case LV_EVENT_LONG_PRESSED:
        if (pulled || app->hub_done) break;
        app->hub_done = true;
        app->menu_player = app->game.now.turn_player;
        lv_indev_wait_release(lv_indev_active());
        life_open_page(context, PAGE_MENU);
        break;
    case LV_EVENT_RELEASED:
        app->drag_to = LIFE_NOBODY;
        if (app->hub_done) break;
        if (!pulled) {
            pass_from_hub(context);
            break;
        }
        app->menu_player = side;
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
    const life_places_t places = life_places(app);
    bool pairs = places.players == 4 && places.pairs;

    app->drag_to = LIFE_NOBODY;
    app->dragging = false;
    app->carried = LIFE_TOTAL;
    app->table = ar_ui_box(box, LIFE_DISPLAY_SIZE, LIFE_DISPLAY_SIZE);
    lv_obj_set_clickable(app->table, true);
    lv_obj_add_event_cb(app->table, on_draw, LV_EVENT_DRAW_MAIN, context);
    lv_obj_add_event_cb(app->table, on_touch, LV_EVENT_ALL, context);
    for (int i = 0; i < places.players; i++) {
        int face = life_facing(places, i);
        spot_t number = life_spot(places, i);
        int step = pairs ? PAIR_STEP_X : STEP_X;
        int inwards = note_inwards(places, i);
        app->seat_look[i] = LOOK_NORMAL;
        app->seat_corner[i] = false;
        app->seat_life[i] = add_label(app->table, "", &ar_font_44, beside(number, face, 0, NUMBER_Y), face);
        app->seat_note[i] = add_label(app->table, "", &ar_font_16, beside(number, face, inwards, NOTE_Y), face);
        add_label(app->table, life_seat_short(app, i), &ar_font_16, beside(number, face, inwards, NAME_Y), face);
        for (int which = 0; which < 2; which++) {
            app->seat_held[i][which] = add_label(app->table, held[which].icon, &ar_icons_16, held_spot(app, i, which), face);
            lv_obj_set_style_text_color(app->seat_held[i][which], lv_color_hex(held[which].color), 0);
        }
        add_label(app->table, "-", &ar_font_22, beside(number, face, -step, NUMBER_Y), face);
        add_label(app->table, "+", &ar_font_22, beside(number, face, step, NUMBER_Y), face);
    }
    app->hub = ar_ui_circle(app->table, HUB_SIZE, AR_COLOR_BACKGROUND);
    lv_obj_center(app->hub);
    lv_obj_set_style_border_width(app->hub, 5, 0);
    lv_obj_set_clickable(app->hub, true);
    lv_obj_add_event_cb(app->hub, on_hub, LV_EVENT_ALL, context);
    app->hub_turn = ar_ui_label(app->hub, "", &ar_icons_16, AR_COLOR_TEXT);
    lv_obj_align(app->hub_turn, LV_ALIGN_CENTER, 0, -11);
    app->hub_clock = ar_ui_label(app->hub, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->hub_clock, LV_ALIGN_CENTER, 0, 10);
    app->drag_line = lv_line_create(app->table);
    lv_obj_set_style_line_color(app->drag_line, lv_color_white(), 0);
    lv_obj_set_style_line_opa(app->drag_line, LV_OPA_80, 0);
    lv_obj_set_style_line_width(app->drag_line, DRAG_WIDTH, 0);
    lv_obj_set_style_line_rounded(app->drag_line, true, 0);
    lv_obj_set_clickable(app->drag_line, false);
    lv_obj_set_hidden(app->drag_line, true);
    /* Over everything, larger than the finger that carries it. */
    app->carried_icon = ar_ui_label(app->table, AR_ICON_CROWN, &ar_icons_36, AR_COLOR_YELLOW);
    lv_obj_set_style_bg_color(app->carried_icon, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(app->carried_icon, LV_OPA_80, 0);
    lv_obj_set_style_radius(app->carried_icon, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(app->carried_icon, 14, 0);
    lv_obj_set_hidden(app->carried_icon, true);
}

/* ---------- how people sit ---------- */

#define SEATING_WIDTH 136
#define SEATING_HEIGHT 160
#define SEATING_RADIUS 63
#define SEATING_LIFE 43   /* from the centre of the picture */
#define SEATING_NAME 21   /* above the life, for who reads it */
#define SEATING_MIDDLE_Y (SEATING_WIDTH / 2)
#define SEATING_TURN_MS 320

static life_places_t seating(const life_app_t *app)
{
    return (life_places_t){.players = app->seating_begins ? app->new_players : app->game.now.players,
                           .pairs = app->seating_pairs,
                           .turned = app->seating_turned};
}

static void on_draw_seating(lv_event_t *event)
{
    const life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    bool one_life = life_index_of(event) == LIFE_ONE_LIFE;
    const life_places_t places = seating(app);
    int half = 180 / places.players - 1;
    lv_draw_arc_dsc_t arc;
    lv_area_t area;

    lv_obj_get_coords(lv_event_get_current_target(event), &area);
    lv_draw_arc_dsc_init(&arc);
    arc.center = (lv_point_t){area.x1 + SEATING_WIDTH / 2, area.y1 + SEATING_MIDDLE_Y};
    arc.radius = SEATING_RADIUS;
    arc.width = one_life ? 10 : SEATING_RADIUS;
    arc.opa = one_life == app->seating_one ? LV_OPA_COVER : LV_OPA_50;
    for (int i = 0; i < places.players; i++) {
        arc.color = life_seat_color(app, i);
        int center = slice_center(places, i) + app->seating_behind - app->seating_facing;
        arc.start_angle = whole_turn(center - half);
        arc.end_angle = whole_turn(center + half);
        lv_draw_arc(lv_event_get_layer(event), &arc);
    }
    if (one_life != app->seating_one) return;
    arc.color = lv_color_white();
    arc.radius = SEATING_WIDTH / 2;
    arc.width = 3;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(lv_event_get_layer(event), &arc);
}

/* Which way a player reads, also on the way from one place to the next. With
 * two per side, whoever changes sides turns around on the way. */
static int face_at(bool pairs, int angle)
{
    if (!pairs) return angle + 270;
    angle = whole_turn(angle);
    if (angle >= 135 && angle < 225) return (angle - 135) * 2;
    if (angle >= 225 && angle < 315) return 180;
    if (angle >= 315) return 180 + (angle - 315) * 2;
    return angle < 45 ? 270 + angle * 2 : 0;
}

static void place_seat_label(const life_app_t *app, lv_obj_t *label, spot_t spot, int face)
{
    spot = beside((spot_t){0, 0}, whole_turn(-app->seating_facing), spot.x, spot.y);
    lv_obj_align(label, LV_ALIGN_CENTER, spot.x, spot.y + SEATING_MIDDLE_Y - SEATING_HEIGHT / 2);
    lv_obj_set_style_transform_rotation(label, whole_turn(face - app->seating_facing) * 10, 0);
}

/* Turned as in the game: it shows from where each one reads. */
static void place_seats(const life_app_t *app)
{
    const life_places_t places = seating(app);
    bool pairs = places.players == 4 && places.pairs;

    for (int i = 0; i < places.players; i++) {
        int angle = whole_turn(slice_center(places, i) + app->seating_behind);
        int face = whole_turn(face_at(pairs, angle));
        spot_t life = {along(angle, pairs ? 38 : SEATING_LIFE).x, along(angle, pairs ? 48 : SEATING_LIFE).y};

        place_seat_label(app, app->seating_life[i], life, face);
        place_seat_label(app, app->seating_name[i], beside(life, face, 0, -SEATING_NAME), face);
    }
}

static lv_obj_t *add_seat_label(lv_obj_t *picture, const char *text, const lv_font_t *font)
{
    lv_obj_t *label = ar_ui_label(picture, text, font, AR_COLOR_TEXT);

    lv_obj_set_style_transform_pivot_x(label, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(label, lv_pct(50), 0);
    return label;
}

static void on_seating_step(lv_anim_t *animation, int32_t behind)
{
    life_app_t *app = lv_anim_get_user_data(animation);

    /* A page that was just replaced lives a little longer. */
    if (animation->var != app->seating_picture[LIFE_ALL_LIVES]) return;
    app->seating_behind = behind;
    place_seats(app);
    lv_obj_invalidate(app->seating_picture[LIFE_ALL_LIVES]);
    lv_obj_invalidate(app->seating_picture[LIFE_ONE_LIFE]);
}

/* The places already changed; the pictures turn from where they are now. */
void life_seating_turn(life_app_t *app, int detents)
{
    lv_anim_t animation;

    app->seating_behind = LV_CLAMP(-720, app->seating_behind - detents * 360 / seating(app).players, 720);
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, app->seating_picture[LIFE_ALL_LIVES]);
    lv_anim_set_custom_exec_cb(&animation, on_seating_step);
    lv_anim_set_user_data(&animation, app);
    lv_anim_set_values(&animation, app->seating_behind, 0);
    lv_anim_set_duration(&animation, SEATING_TURN_MS);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
    lv_anim_start(&animation);
}

void life_seating_refresh(life_app_t *app)
{
    for (int way = LIFE_ALL_LIVES; way <= LIFE_ONE_LIFE; way++) {
        bool chosen = (way == LIFE_ONE_LIFE) == app->seating_one;
        lv_obj_t *name = lv_obj_get_child(app->seating_picture[way], -1);
        lv_obj_set_style_text_color(name, lv_color_hex(chosen ? AR_COLOR_TEXT : AR_COLOR_MUTED), 0);
        lv_obj_invalidate(app->seating_picture[way]);
    }
}

void life_seating_build(ar_app_context_t *context, lv_obj_t *box, int facing, lv_event_cb_t on_chosen)
{
    static const char *const names[] = {"Todos na mesa", "Um por vez"};
    life_app_t *app = ar_app_data(context);
    const life_places_t places = seating(app);

    app->seating_facing = facing;
    app->seating_behind = 0;
    lv_obj_align(ar_ui_label(box, "Gire para trocar de lugar", &ar_font_16, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -122);
    for (int way = LIFE_ALL_LIVES; way <= LIFE_ONE_LIFE; way++) {
        lv_obj_t *choice = ar_ui_box(box, SEATING_WIDTH, SEATING_HEIGHT);
        lv_obj_set_user_data(choice, (void *)(intptr_t)way);
        lv_obj_align(choice, LV_ALIGN_CENTER, way == LIFE_ALL_LIVES ? -72 : 72, -26);
        lv_obj_set_clickable(choice, true);
        lv_obj_add_event_cb(choice, on_draw_seating, LV_EVENT_DRAW_MAIN, context);
        lv_obj_add_event_cb(choice, on_chosen, LV_EVENT_CLICKED, context);
        app->seating_picture[way] = choice;
        char text[12];
        if (way == LIFE_ALL_LIVES) {
            for (int i = 0; i < places.players; i++) {
                lv_snprintf(text, sizeof(text), "%.3s", life_seat_short(app, i));
                app->seating_name[i] = add_seat_label(choice, text, &ar_font_16);
                lv_snprintf(text, sizeof(text), "%d", app->seating_begins ? app->new_start : app->game.now.life[i]);
                app->seating_life[i] = add_seat_label(choice, text, &ar_font_22);
            }
            place_seats(app);
        } else {
            lv_snprintf(text, sizeof(text), "%d", app->seating_begins ? app->new_start : app->game.now.life[app->game.now.turn_player]);
            add_label(choice, text, &ar_font_32, (spot_t){0, SEATING_MIDDLE_Y - SEATING_HEIGHT / 2}, 0);
        }
        lv_obj_align(ar_ui_label(choice, names[way], &ar_font_16, AR_COLOR_TEXT), LV_ALIGN_BOTTOM_MID, 0, 0);
    }
}
