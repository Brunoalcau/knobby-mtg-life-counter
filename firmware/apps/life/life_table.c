#include <string.h>

#include "life_app.h"

/* The table seen from above: one slice per player, each read from its side.
 *
 *   tap on - or +            one life; hold for ten, and ten more while held
 *   tap on a player          lights the player; the knob changes the life
 *   hold the number          opens the player; a tap never does, since one that
 *                            misses the + would leave the table
 *   tap on the edge          opens the counters this player has; hold one to correct only it
 *   tap on a player          right after the draw: that one begins instead
 *   tap on what changed      takes that move back
 *   drag the crown or gate   gives it to the player where it is dropped
 *   drag to another player   attack; dragging to the centre attacks everyone
 *   tap on the centre        passes the turn, or goes on when the clock is paused; hold it for the menu, turned to whose turn it is
 *   arrow at the edge        menu, turned to that player
 *   pull the centre          the same */

#define CENTER (LIFE_DISPLAY_SIZE / 2)
#define HUB_SIZE 76
#define HUB_TURN_Y -11
#define HUB_CLOCK_Y 10
#define HUB_DROP 44      /* easier to hit than it looks */
#define SLICE_RADIUS 262 /* past the display even in the middle of a side */
#define GAP 4
#define RIM 6
#define LIFE_RADIUS 106
#define STEP_X 58        /* from the number to its - and + */
#define NUMBER_Y 4       /* a little lower, away from the name */
#define NOTE_Y 31        /* between the number and what is at the edge */
#define NOTE_TOP 25
#define NOTE_END 48
#define NAME_Y -34
#define PAIR_X 76        /* with two per side */
#define PAIR_Y 60
#define PAIR_STEP_X 44
#define STEP_REACH 22    /* a finger this near to - or + never means the edge */
#define ARROW_RADIUS 167
#define ARROW_REACH 30   /* a finger this near means the arrow */
#define BAND_WIDTH 29    /* at the edge: the counters */
#define BAND_TEXT 163    /* free of the white rim */
#define BAND_FROM 147    /* nearer to the centre is the "-", often tapped fast */
#define BAND_NEAR 133    /* below the number there is nothing else to hit */
#define BAND_HALF_MAX 60 /* degrees to each side; more would be hard to read */
#define ARROW_TILE 14    /* degrees of the band that belong to the arrow */
#define MORE_TILE 11     /* and to how many more counters there are */
#define TILE_PAD 6       /* free around the text of each part */
#define TILE_MORE 0xFE
#define TAP_NUMBER 30    /* half of the area that belongs to the number */
#define TAP_AROUND 8     /* a finger this near to the words still hits them */
#define DRAG_MIN 24
#define DRAG_WIDTH 8
#define CHANGE_PAD 9     /* around what changed, beside its text */
#define CHANGE_END -18   /* below this it is the number */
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

/* What is at the edge goes from left, for who reads it, against the clock. */
typedef struct { int left, width, tiles; } band_t;

static bool two_per_side(life_places_t places) { return places.players == 4 && places.pairs; }

static int band_half(life_places_t places) { return LV_MIN(180 / places.players, BAND_HALF_MAX) - 1; }

/* The arrow is at the left of who reads; with two per side, away from the neighbour. */
static bool arrow_at_right(life_places_t places, int player)
{
    return two_per_side(places) && slice_center(places, player) % 360 < life_facing(places, player) + 90;
}

static band_t band_of(life_places_t places, int player)
{
    int half = band_half(places);
    int left = slice_center(places, player) % 360 + half - (arrow_at_right(places, player) ? 0 : ARROW_TILE);

    return (band_t){.left = left, .width = 2 * half - ARROW_TILE, .tiles = places.players == 4 ? 3 : 4};
}

static int tiles_of(const life_app_t *app, int player)
{
    int count = 0;

    while (count < LIFE_TILES_MAX && app->seat_band[player][count] != 0) count++;
    return count;
}

/* Where a part begins; the one after the last is where the band ends. Damage
 * from a commander also says from whom, so it gets half as much again. */
static int tile_edge(const life_app_t *app, int player, int tile)
{
    const band_t band = band_of(life_places(app), player);
    const uint8_t *shown = app->seat_band[player];
    int count = tiles_of(app, player);
    int width = band.width;
    int before = 0, all = 0;

    if (tile == count) return band.left - band.width;
    if (shown[count - 1] == TILE_MORE) {
        width -= MORE_TILE;
        count--;
    }
    for (int i = 0; i < count; i++) {
        int weight = shown[i] < LIFE_POISON ? 3 : 2;
        all += weight;
        if (i < tile) before += weight;
    }
    return band.left - width * before / all;
}

static bool arrow_in_band(const life_app_t *app, int player) { return app->seat_band[player][0] != 0; }

static int arrow_angle(const life_app_t *app, int player)
{
    const life_places_t places = life_places(app);
    int center = slice_center(places, player) % 360;

    int turn = band_half(places) - ARROW_TILE / 2;

    if (!arrow_in_band(app, player)) return center;
    return whole_turn(center + (arrow_at_right(places, player) ? -turn : turn));
}

static spot_t arrow_spot(const life_app_t *app, int player)
{
    return along(arrow_angle(app, player), ARROW_RADIUS);
}

/* The two that only one player can hold: one on each side of the name. */
static const struct { life_what_t what; const char *icon; uint32_t color; } held[2] = {
    {LIFE_MONARCH, AR_ICON_CROWN, AR_COLOR_YELLOW},
    {LIFE_INITIATIVE, AR_ICON_GATE, 0x4FC3F7},
};

/* Half the width of the name, or of what changed when that is in its place. */
static int name_half(const life_app_t *app, int player)
{
    bool changed = life_move_change(app, player) != 0 && app->seat_change[player] != NULL;
    const char *text = changed ? lv_label_get_text(app->seat_change[player]) : life_seat_short(app, player);
    lv_point_t size;

    lv_text_get_size(&size, text, changed ? &ar_icons_16 : &ar_font_16, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x / 2 + (changed ? CHANGE_PAD : 0);
}

/* With two per side, what changed makes room for the crown and the gate, or the
 * centre would hide one of them. */
static int change_side(const life_app_t *app, int player)
{
    const life_state_t *now = &app->game.now;
    bool holds = life_get(now, player, held[0].what) || life_get(now, player, held[1].what);

    return holds && life_move_change(app, player) != 0 ? -note_inwards(life_places(app), player) : 0;
}

static spot_t held_spot(const life_app_t *app, int player, int which)
{
    const life_places_t places = life_places(app);
    int away = name_half(app, player) + HELD_GAP;

    return beside(life_spot(places, player), life_facing(places, player),
                  change_side(app, player) + (which == 0 ? -away : away), NAME_Y);
}

/* The part of the edge under the finger: -1 for the arrow, or LIFE_NOWHERE. */
#define LIFE_NOWHERE (-2)
static int tile_at(const life_app_t *app, int player, spot_t point)
{
    const life_places_t places = life_places(app);
    spot_t number = life_spot(places, player);
    spot_t right = along(life_facing(places, player), 100);
    int side = ((point.x - number.x) * right.x + (point.y - number.y) * right.y) / 100;
    int from = LV_ABS(side) < TAP_NUMBER ? BAND_NEAR : BAND_FROM;
    const band_t band = band_of(life_places(app), player);
    int count = tiles_of(app, player);

    if (count == 0 || point.x * point.x + point.y * point.y < from * from) return LIFE_NOWHERE;
    int past = whole_turn(band.left - lv_atan2(point.y, point.x));
    if (past < band.width) {
        int tile = 0;
        while (tile + 1 < count && past >= band.left - tile_edge(app, player, tile + 1)) tile++;
        return tile;
    }
    bool on_arrow = arrow_at_right(places, player) ? past <= band.width + ARROW_TILE + 1 : past >= 360 - ARROW_TILE - 1;
    return on_arrow ? -1 : LIFE_NOWHERE;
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

static lv_color_t tile_color(const life_app_t *app, int player, uint8_t shown)
{
    lv_color_t color = shown == TILE_MORE ? lv_color_hex(AR_COLOR_TEXT) : life_mark_color(app, (life_what_t)shown);
    return app->seat_look[player] == LOOK_OUT ? lv_color_mix(color, lv_color_black(), LV_OPA_40) : color;
}

static void draw_band(lv_layer_t *layer, const life_app_t *app, int player, lv_point_t center)
{
    const band_t band = band_of(life_places(app), player);
    int count = tiles_of(app, player);
    lv_draw_arc_dsc_t arc;

    if (count == 0) return;
    lv_draw_arc_dsc_init(&arc);
    arc.center = center;
    arc.radius = CENTER;
    /* Black under everything: it is what separates one from the other. */
    arc.color = lv_color_black();
    arc.width = BAND_WIDTH + 2;
    arc.start_angle = whole_turn(band.left - band.width - 1);
    arc.end_angle = whole_turn(band.left + 1);
    lv_draw_arc(layer, &arc);
    arc.width = BAND_WIDTH;
    for (int tile = 0; tile < count; tile++) {
        uint8_t shown = app->seat_band[player][tile];
        arc.color = tile_color(app, player, shown);
        arc.start_angle = whole_turn(tile_edge(app, player, tile + 1) + (tile + 1 < count ? 1 : 0));
        arc.end_angle = whole_turn(tile_edge(app, player, tile));
        lv_draw_arc(layer, &arc);
    }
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
    for (int i = 0; i < places.players; i++) draw_band(layer, app, i, (lv_point_t){area.x1 + CENTER, area.y1 + CENTER});
    edge.color = lv_color_white();
    edge.opa = LV_OPA_80;
    edge.width = 3;
    edge.round_start = edge.round_end = true;
    for (int i = 0; i < places.players; i++) {
        spot_t arrow = arrow_spot(app, i);
        int face = arrow_angle(app, i) + 270;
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

/* What changed is also the button that takes it back. It has the place of the
 * name for a moment, so that the counters stay where they are. */
static void show_change(life_app_t *app, int player, int change)
{
    char text[16] = "";

    if (change != 0) lv_snprintf(text, sizeof(text), AR_ICON_UNDO " %+d", change);
    life_set_text(app->seat_change[player], text);
    lv_obj_set_hidden(app->seat_change[player], change == 0);
    const life_places_t places = life_places(app);
    spot_t middle = beside(life_spot(places, player), life_facing(places, player), change_side(app, player), NAME_Y);
    lv_obj_align(app->seat_change[player], LV_ALIGN_CENTER, middle.x, middle.y);
    lv_obj_set_hidden(app->seat_name[player], change != 0);
    for (int which = 0; which < 2; which++) {
        spot_t spot = held_spot(app, player, which);
        lv_obj_align(app->seat_held[player][which], LV_ALIGN_CENTER, spot.x, spot.y);
    }
}

static void show_band(life_app_t *app, int player)
{
    const band_t band = band_of(life_places(app), player);
    life_what_t marks[LIFE_TILES_MAX];
    uint8_t shown[LIFE_TILES_MAX] = {0};
    int all = life_shown_marks(app, player, marks, band.tiles);
    int count = LV_MIN(all, band.tiles);

    for (int tile = 0; tile < count; tile++) shown[tile] = (uint8_t)marks[tile];
    if (all > band.tiles) shown[count++] = TILE_MORE;
    if (memcmp(shown, app->seat_band[player], sizeof(shown)) != 0) {
        memcpy(app->seat_band[player], shown, sizeof(shown));
        lv_obj_invalidate(app->table);
    }
    for (int tile = 0; tile < LIFE_TILES_MAX; tile++) {
        lv_obj_t *label = app->seat_tile[player][tile];
        char text[24];

        lv_obj_set_hidden(label, tile >= count);
        if (tile >= count) {
            life_set_text(label, "");
            continue;
        }
        if (shown[tile] == TILE_MORE) lv_snprintf(text, sizeof(text), "+%d", all - band.tiles);
        else life_mark_text(app, player, (life_what_t)shown[tile], true, text, sizeof(text));
        if (shown[tile] < LIFE_POISON) {
            /* Wide letters and two digits do not fit beside the icon in a small part. */
            int room = (tile_edge(app, player, tile) - tile_edge(app, player, tile + 1)) * BAND_TEXT * 157 / (90 * 100);
            lv_point_t wide;
            lv_text_get_size(&wide, text, &ar_icons_16, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (wide.x > room - TILE_PAD) life_mark_text(app, player, (life_what_t)shown[tile], false, text, sizeof(text));
        }
        life_set_text(label, text);
        int angle = whole_turn((tile_edge(app, player, tile) + tile_edge(app, player, tile + 1)) / 2);
        spot_t spot = along(angle, BAND_TEXT);
        lv_obj_align(label, LV_ALIGN_CENTER, spot.x, spot.y);
        lv_obj_set_style_transform_rotation(label, whole_turn(angle + 270) * 10, 0);
        bool dark = app->seat_look[player] == LOOK_OUT;
        lv_obj_set_style_text_color(label, dark ? lv_color_white() : lv_color_black(), 0);
    }
}

/* The centre is read by whose turn it is. */
static void turn_hub(life_app_t *app, int player)
{
    lv_obj_t *const labels[] = {app->hub_turn, app->hub_clock};
    static const int down[] = {HUB_TURN_Y, HUB_CLOCK_Y};
    int face = life_facing(life_places(app), player);

    for (int i = 0; i < 2; i++) {
        spot_t spot = beside((spot_t){0, 0}, face, 0, down[i]);
        lv_obj_align(labels[i], LV_ALIGN_CENTER, spot.x, spot.y);
        lv_obj_set_style_transform_rotation(labels[i], face * 10, 0);
    }
    lv_obj_set_style_border_color(app->hub, life_text_color(app, player), 0);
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
        if (look != app->seat_look[i]) {
            app->seat_look[i] = (uint8_t)look;
            lv_obj_set_style_text_color(app->seat_life[i], lv_color_hex(look == LOOK_OUT ? AR_COLOR_DISABLED : AR_COLOR_TEXT), 0);
            lv_obj_invalidate(app->table);
        }
        show_change(app, i, life_move_change(app, i));
        show_band(app, i);
        life_set_number(app->seat_life[i], now->life[i]);
        if (app->begins_left_ms > 0 && i == now->first_player) life_show_words(app->seat_note[i], "Começa", &ar_font_16);
        else if (app->begins_left_ms > 0) life_show_words(app->seat_note[i], "Eu começo", &ar_font_16);
        else if (app->passed_left_ms > 0 && i == now->turn_player) life_show_words(app->seat_note[i], "Sua vez", &ar_font_16);
        else if (out) life_show_words(app->seat_note[i], "Derrotado", &ar_font_16);
        else if (life_winner(now) == i) life_show_words(app->seat_note[i], "Venceu", &ar_font_16);
        else life_show_words(app->seat_note[i], "", &ar_font_16);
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
    /* During the draw it goes around too, or it would tell the result before. */
    turn_hub(app, app->spin_left > 0 ? lit : now->turn_player);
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
    int tile = tile_at(app, player, point);
    int step = LV_ABS(side) - (two_per_side(places) ? PAIR_STEP_X : STEP_X);

    if (step * step + (down - NUMBER_Y) * (down - NUMBER_Y) < STEP_REACH * STEP_REACH) return side < 0 ? ON_MINUS : ON_PLUS;
    if (tile == -1) return ON_ARROW;
    if (tile >= 0) return ON_MARKS;
    if (life_move_change(app, player) != 0 && down < CHANGE_END &&
        LV_ABS(side - change_side(app, player)) < name_half(app, player) + TAP_AROUND) return ON_CHANGE;
    /* What is beside the words belongs to - and +, and what is past them to the arrow. */
    int reach = LV_MAX(lv_obj_get_width(app->seat_note[player]) / 2 + TAP_AROUND, TAP_NUMBER);
    if (app->begins_left_ms > 0 && down > NOTE_TOP && down < NOTE_END && LV_ABS(side - note_inwards(places, player)) < reach) return ON_PLAYER;
    if (!arrow_in_band(app, player) && dx * dx + dy * dy < ARROW_REACH * ARROW_REACH) return ON_ARROW;
    if (held_at(app, player, point) != LIFE_TOTAL) return ON_PLAYER;
    if (side < -TAP_NUMBER) return ON_MINUS;
    if (side > TAP_NUMBER) return ON_PLUS;
    return ON_PLAYER;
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
        uint8_t shown = app->seat_band[app->player][tile_at(app, app->player, point)];
        if (shown != TILE_MORE) app->adjusted = (life_what_t)shown;
        life_open_page(context, shown == TILE_MORE ? PAGE_MARKS : PAGE_ADJUST);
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
        memset(app->seat_band[i], 0, sizeof(app->seat_band[i]));
        app->seat_life[i] = add_label(app->table, "", &ar_font_44, beside(number, face, 0, NUMBER_Y), face);
        app->seat_note[i] = add_label(app->table, "", &ar_font_16, beside(number, face, inwards * 3 / 2, NOTE_Y), face);
        app->seat_name[i] = add_label(app->table, life_seat_short(app, i), &ar_font_16, beside(number, face, 0, NAME_Y), face);
        app->seat_change[i] = add_label(app->table, "", &ar_icons_16, beside(number, face, 0, NAME_Y), face);
        /* Dark, but still of this player. */
        lv_obj_set_style_bg_color(app->seat_change[i], lv_color_mix(life_seat_color(app, i), lv_color_black(), LV_OPA_30), 0);
        lv_obj_set_style_bg_opa(app->seat_change[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(app->seat_change[i], 7, 0);
        lv_obj_set_style_pad_hor(app->seat_change[i], CHANGE_PAD, 0);
        lv_obj_set_style_pad_ver(app->seat_change[i], 4, 0);
        lv_obj_set_hidden(app->seat_change[i], true);
        /* Turned by a little at least, to have the middle as the pivot. */
        for (int tile = 0; tile < LIFE_TILES_MAX; tile++) app->seat_tile[i][tile] = add_label(app->table, "", &ar_icons_16, number, 1);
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
    app->hub_turn = add_label(app->hub, "", &ar_icons_16, (spot_t){0, HUB_TURN_Y}, 1);
    app->hub_clock = add_label(app->hub, "", &ar_font_16, (spot_t){0, HUB_CLOCK_Y}, 1);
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
