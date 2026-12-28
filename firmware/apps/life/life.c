#include "life_app.h"

#include <string.h>

/* Life counter for 1 to 4 players. The device lies in the middle of the table,
 * or shows one player. Everything is saved, so a game survives a power off. */

#define KEY_GAME "game"
#define KEY_TIMES "times"
#define KEY_CLOCK "clock"  /* only the total: how 0.4 saved it */
#define KEY_FACE "face"
#define KEY_DIE "die"
#define KEY_ONE_LIFE "onelife"
#define KEY_TURNED "turned"
#define KEY_MODE "mode"
#define DEFAULT_PLAYERS 4
#define DEFAULT_START 40
#define COMMANDER_START 40
#define HELD_STEP 5      /* while - or + is held */

#define TICK_MS 250
#define SPIN_MS 90
#define SPIN_ROUNDS 4

#define STATS_BAR_HEIGHT 76
#define STATS_BAR_BOTTOM 128

/* All of them dark enough for white text. The first four are the usual ones. */
const uint32_t life_palette[LIFE_COLOR_COUNT] = {
    0xF26A0A, 0x7C3AED, 0x0A9B6E, 0x2563EB, 0xDC2626, 0xDB2777,
    0x0891B2, 0x4D7C0F, 0xB7791F, 0x8B5A2B, 0x64748B, 0x1E3A8A,
    0x9F1239, 0x0F766E, 0xC026D3, 0x4F46E5, 0x15803D, 0x334155,
};

/* The names are short enough to stay under an icon. A commander has the colour
 * of its player. */
static const struct { const char *icon; uint32_t color; const char *name; } looks[LIFE_MANA] = {
    [LIFE_COMMANDER] = {AR_ICON_FIST, 0, "Cmd J1"},
    [LIFE_COMMANDER + 1] = {AR_ICON_FIST, 0, "Cmd J2"},
    [LIFE_COMMANDER + 2] = {AR_ICON_FIST, 0, "Cmd J3"},
    [LIFE_COMMANDER + 3] = {AR_ICON_FIST, 0, "Cmd J4"},
    [LIFE_POISON] = {AR_ICON_SKULL, 0x3DDC84, "Veneno"},
    [LIFE_RADIATION] = {AR_ICON_RADIATION, 0xB4E51D, "Radiação"},
    [LIFE_TAX] = {AR_ICON_COINS, 0xFFB74D, "Taxa"},
    [LIFE_PARTNER_TAX] = {AR_ICON_PAIR, 0xFFB74D, "Taxa 2"},
    [LIFE_ENERGY] = {AR_ICON_BOLT, 0xFF9F40, "Energia"},
    [LIFE_EXPERIENCE] = {AR_ICON_STAR, 0x4FC3F7, "Exper."},
    [LIFE_TREASURE] = {AR_ICON_GEM, AR_COLOR_YELLOW, "Tesouro"},
    [LIFE_FOOD] = {AR_ICON_APPLE, 0xFF6B6B, "Comida"},
    [LIFE_STORM] = {AR_ICON_WIND, 0x4DD0C1, "Tempest."},
    [LIFE_MONARCH] = {AR_ICON_CROWN, AR_COLOR_YELLOW, "Monarca"},
    [LIFE_INITIATIVE] = {AR_ICON_GATE, 0x4FC3F7, "Iniciat."},
    [LIFE_BLESSING] = {AR_ICON_INFINITY, 0xE0C3FF, "Bênção"},
    [LIFE_GAVE_UP] = {AR_ICON_FLAG, AR_COLOR_MUTED, "Desistiu"},
};

static const uint32_t mana_colors[LIFE_MANA_COLORS] = {0xF5F0D8, 0x42A5F5, 0x5B4B6B, 0xE53935, 0x43A047, 0x9E9E9E};
static const uint8_t start_choices[] = {20, 30, 40};
#define START_CHOICES ((int)sizeof(start_choices))

/* ---------- shared ---------- */

void life_set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

void life_set_number(lv_obj_t *label, int number)
{
    char text[12];
    lv_snprintf(text, sizeof(text), "%d", number);
    life_set_text(label, text);
}

lv_color_t life_seat_color(const life_app_t *app, int player)
{
    return lv_color_hex(life_palette[app->seats.color[player]]);
}

lv_color_t life_text_color(const life_app_t *app, int player)
{
    return life_color_on_black(app->seats.color[player]);
}

lv_color_t life_color_on_black(int color)
{
    return lv_color_mix(lv_color_hex(life_palette[color]), lv_color_white(), LV_OPA_60);
}

const char *life_seat_short(const life_app_t *app, int player)
{
    static const char *const usual[LIFE_PLAYERS_MAX] = {"J1", "J2", "J3", "J4"};
    return app->seats.name[player][0] != '\0' ? app->seats.name[player] : usual[player];
}

const char *life_seat_long(const life_app_t *app, int player)
{
    static const char *const usual[LIFE_PLAYERS_MAX] = {"Jogador 1", "Jogador 2", "Jogador 3", "Jogador 4"};
    return app->seats.name[player][0] != '\0' ? app->seats.name[player] : usual[player];
}

/* ANA is AN; ANDRE, who sits after ANA, is AD. */
void life_seat_tag(const life_app_t *app, int player, char tag[LIFE_TAG_SIZE])
{
    char tags[LIFE_PLAYERS_MAX][LIFE_TAG_SIZE];

    for (int i = 0; i <= player; i++) {
        /* Who plays alone has opponents, but they are not the ones of the last table. */
        const char *name = life_alone(app) ? "" : app->seats.name[i];
        bool free = false;

        for (int second = 1; name[0] != '\0' && !free; second++) {
            if (name[second] == ' ') continue;
            tags[i][0] = name[0];
            tags[i][1] = name[second];
            tags[i][2] = '\0';
            free = true;
            for (int before = 0; before < i; before++) free &= strcmp(tags[before], tags[i]) != 0;
            if (name[second] == '\0') break;
        }
        if (!free) lv_snprintf(tags[i], LIFE_TAG_SIZE, "J%c", '1' + i);
    }
    memcpy(tag, tags[player], LIFE_TAG_SIZE);
}

/* Whose commander: its name, or the player's, or only the number. */
static void mark_name(const life_app_t *app, life_what_t what, char *text, size_t size)
{
    int from = what - LIFE_COMMANDER;
    bool commander = what >= LIFE_COMMANDER && what < LIFE_POISON;

    if (commander && life_commander_of(app, from) != NULL) lv_snprintf(text, size, "%s", life_commander_of(app, from));
    else if (commander && !life_alone(app) && app->seats.name[from][0] != '\0') lv_snprintf(text, size, "Cmd %s", app->seats.name[from]);
    else lv_snprintf(text, size, "%s", life_name(what));
}

lv_color_t life_mark_color(const life_app_t *app, life_what_t what)
{
    if (what >= LIFE_COMMANDER && what < LIFE_POISON) return life_text_color(app, what - LIFE_COMMANDER);
    return lv_color_hex(looks[what].color);
}

static void set_font(lv_obj_t *label, const lv_font_t *font)
{
    if (lv_obj_get_style_text_font(label, LV_PART_MAIN) != font) lv_obj_set_style_text_font(label, font, 0);
}

void life_show_words(lv_obj_t *label, const char *text, const lv_font_t *font)
{
    set_font(label, font);
    lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, 0);
    life_set_text(label, text);
}

int life_shown_marks(const life_app_t *app, int player, life_what_t *marks, int most)
{
    life_what_t all[LIFE_MANA];
    int count = life_marks(&app->game.now, player, all, LIFE_MANA);
    int shown = 0;

    for (int i = 0; i < count; i++) {
        if (app->page == PAGE_TABLE && (all[i] == LIFE_MONARCH || all[i] == LIFE_INITIATIVE)) continue;
        if (shown < most) marks[shown] = all[i];
        shown++;
    }
    return shown;
}

void life_mark_text(const life_app_t *app, int player, life_what_t what, bool icon, char *text, size_t size)
{
    int value = life_get(&app->game.now, player, what);
    char tag[LIFE_TAG_SIZE];
    int used = 0;

    /* From whom, since two colours can be close. */
    if (what < LIFE_POISON) {
        life_seat_tag(app, what - LIFE_COMMANDER, tag);
        used = lv_snprintf(text, size, "%s ", tag);
    }
    if (!icon) lv_snprintf(text + used, size - (size_t)used, "%d", value);
    else if (life_is_yes_or_no(what)) lv_snprintf(text + used, size - (size_t)used, "%s", looks[what].icon);
    else lv_snprintf(text + used, size - (size_t)used, "%s %d", looks[what].icon, value);
}

void life_show_marks(const life_app_t *app, lv_obj_t *label, int player, int most)
{
    const life_state_t *state = &app->game.now;
    life_what_t marks[LIFE_MANA];
    int count = life_shown_marks(app, player, marks, most);
    char text[160] = "";
    int used = 0;

    for (int i = 0; i < LV_MIN(count, most); i++) {
        life_what_t what = marks[i];
        lv_color_t color = life_mark_color(app, what);
        used += lv_snprintf(text + used, sizeof(text) - (size_t)used, "%s#%02X%02X%02X ", i > 0 ? "  " : "",
                            color.red, color.green, color.blue);
        /* From whom, since two colours can be close. */
        if (what < LIFE_POISON) {
            char tag[LIFE_TAG_SIZE];
            life_seat_tag(app, what - LIFE_COMMANDER, tag);
            used += lv_snprintf(text + used, sizeof(text) - (size_t)used, "%s ", tag);
        }
        used += lv_snprintf(text + used, sizeof(text) - (size_t)used, "%s#", looks[what].icon);
        if (life_is_yes_or_no(what)) continue;
        used += lv_snprintf(text + used, sizeof(text) - (size_t)used, " %d", life_get(state, player, what));
    }
    if (count > most) lv_snprintf(text + used, sizeof(text) - (size_t)used, "  ...");
    set_font(label, &ar_icons_16);
    lv_label_set_recolor(label, true);
    /* Dark behind the icons: their colours must not depend on the slice. */
    lv_obj_set_style_bg_color(label, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(label, count > 0 ? LV_OPA_80 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(label, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(label, 10, 0);
    lv_obj_set_style_pad_ver(label, 4, 0);
    life_set_text(label, text);
}

int life_move_change(const life_app_t *app, int player)
{
    const life_game_t *game = &app->game;

    if (life_in_room(app)) return life_room_change(app, player);
    if (app->move_left_ms == 0 || game->past_count == 0) return 0;
    return game->now.life[player] - game->past[game->past_count - 1].life[player];
}

void life_save(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    /* The game of a room is not of this device alone: it ends with the room. */
    if (life_in_room(app)) {
        life_room_changed(app);
        return;
    }
    ar_app_save_data(context, KEY_GAME, &app->game.now, sizeof(app->game.now));
    ar_app_save_data(context, KEY_TIMES, &app->times, sizeof(app->times));
}

/* A single player has no table to go back to. */
bool life_alone(const life_app_t *app)
{
    return app->game.now.players == 1 && !life_in_room(app);
}

bool life_shows_one(const life_app_t *app)
{
    return app->one_life && app->game.now.players > 1 && !life_in_room(app);
}

/* What the button back to the game is called. */
static const char *back_name(const life_app_t *app)
{
    return life_alone(app) || life_shows_one(app) ? "Pronto" : "Mesa";
}

/* ---------- refresh ---------- */

static const char *outcome_text(life_outcome_t outcome)
{
    switch (outcome) {
    case LIFE_OUT_LIFE: return "Derrotado: sem vida";
    case LIFE_OUT_COMMANDER: return "Derrotado: comandante";
    case LIFE_OUT_POISON: return "Derrotado: veneno";
    case LIFE_OUT_GAVE_UP: return "Desistiu";
    default: return "";
    }
}

static void refresh_player(life_app_t *app)
{
    const life_state_t *now = &app->game.now;
    life_outcome_t outcome = life_outcome(now, app->player);
    int change = life_move_change(app, app->player);
    uint32_t color = AR_COLOR_TEXT;
    char text[8];

    life_set_number(app->life, now->life[app->player]);
    lv_obj_set_style_text_color(app->life, lv_color_hex(outcome == LIFE_ALIVE ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
    lv_arc_set_value(app->arc, LV_CLAMP(0, now->life[app->player], now->start));
    if (change != 0) color = change < 0 ? LIFE_LOSS : LIFE_GAIN;
    lv_obj_set_style_text_color(app->note, lv_color_hex(color), 0);
    lv_snprintf(text, sizeof(text), "%+d", change);
    if (change != 0) life_show_words(app->note, text, &ar_font_32);
    else if (outcome != LIFE_ALIVE) life_show_words(app->note, outcome_text(outcome), &ar_font_16);
    else life_show_marks(app, app->note, app->player, 3);
    lv_obj_set_style_text_color(app->undo, lv_color_hex(life_can_undo(&app->game) ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
}

static void refresh_rows(life_app_t *app)
{
    const life_state_t *now = &app->game.now;

    if (app->page != PAGE_MANA) lv_label_set_text_fmt(app->title, "%s: %d", life_seat_long(app, app->player), now->life[app->player]);
    for (int i = 0; i < app->row_count; i++) {
        life_what_t what = app->row_what[i];
        int value = life_get(now, LV_MAX(app->player, 0), what);
        int limit = what == LIFE_POISON ? now->rules.poison_lethal : what < LIFE_POISON ? now->rules.commander_lethal : 0;
        bool lethal = limit > 0 && value >= limit;
        if (life_is_yes_or_no(what)) life_set_text(app->row_value[i], value ? "Sim" : "Não");
        else life_set_number(app->row_value[i], value);
        lv_obj_set_style_text_color(app->row_value[i], lv_color_hex(lethal ? LIFE_LOSS : value != 0 ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
    }
}

static void light(lv_obj_t *button, bool chosen, uint32_t color)
{
    lv_obj_set_style_bg_color(button, lv_color_hex(chosen ? color : AR_COLOR_SURFACE), 0);
}

/* A cure is only life; what was chosen waits for the damage to come back. */
static unsigned kind_now(const life_app_t *app) { return app->attack_amount < 0 ? 0 : app->attack_kind; }

static void refresh_attack(life_app_t *app)
{
    life_set_number(app->life, app->attack_amount);
    for (int i = 0; i < app->game.now.players; i++) {
        if (app->choice[i] == NULL) continue;
        lv_obj_set_style_bg_color(app->choice[i], (app->attack_targets >> i & 1) == 0 ? lv_color_hex(AR_COLOR_SURFACE) :
                                  life_seat_color(app, i), 0);
    }
    bool heals = app->attack_amount < 0;
    unsigned kind = kind_now(app);
    bool drains = kind & LIFE_ATTACK_DRAIN;
    unsigned kills = life_attack_kills(&app->game.now, app->attack_from, app->attack_targets, app->attack_amount, kind);
    char text[64] = "";

    lv_obj_set_style_text_color(app->life, lv_color_hex(heals ? LIFE_GAIN : AR_COLOR_TEXT), 0);
    if (heals) lv_label_set_text_fmt(app->life, "+%d", -app->attack_amount);
    light(app->option[0], kind & LIFE_ATTACK_COMMANDER, AR_COLOR_PURPLE);
    light(app->option[1], kind & LIFE_ATTACK_POISON, AR_COLOR_PURPLE);
    light(app->option[2], kind & (LIFE_ATTACK_LIFELINK | LIFE_ATTACK_DRAIN), AR_COLOR_PURPLE);
    life_set_text(lv_obj_get_child(app->option[2], 1), drains ? "Dreno" : "Vínculo");
    for (int i = 0; i < 3; i++) lv_obj_set_style_opa(app->option[i], heals ? LV_OPA_40 : LV_OPA_COVER, 0);
    if (kills != 0) {
        size_t used = (size_t)lv_snprintf(text, sizeof(text), "Letal:");
        for (int i = 0; i < app->game.now.players; i++) {
            if (kills >> i & 1) used += (size_t)lv_snprintf(text + used, sizeof(text) - used, " %s", life_seat_short(app, i));
        }
    } else if (heals) {
        lv_snprintf(text, sizeof(text), "Cura");
    } else if (drains) {
        lv_snprintf(text, sizeof(text), "Cada um perde, você ganha %d", app->attack_amount);
    } else if (kind & LIFE_ATTACK_COMMANDER) {
        lv_snprintf(text, sizeof(text), "Dano de comandante");
    }
    life_set_text(app->note, text);
    lv_obj_set_style_text_color(app->note, lv_color_hex(kills != 0 ? LIFE_LOSS : AR_COLOR_MUTED), 0);
}

/* There is no attack of zero: before 1 comes healing 1. */
static void turn_attack(life_app_t *app, int detents)
{
    int step = app->attack_amount > 0 ? app->attack_amount - 1 : app->attack_amount;

    step = LV_CLAMP(-LIFE_COUNT_MAX, step + detents, LIFE_COUNT_MAX - 1);
    app->attack_amount = step >= 0 ? step + 1 : step;
}

static void refresh_adjust(life_app_t *app)
{
    lv_label_set_text_fmt(app->title, "%s: %d", life_seat_long(app, app->player), app->game.now.life[app->player]);
    life_set_number(app->life, life_get(&app->game.now, app->player, app->adjusted));
}

static void refresh_new(life_app_t *app)
{
    lv_label_set_text_fmt(app->title, "Vida inicial: %d", app->new_start);
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (app->choice[i] != NULL) light(app->choice[i], i + 1 == app->new_players, AR_COLOR_PURPLE);
    }
    for (int i = 0; i < START_CHOICES; i++) light(app->option[i], start_choices[i] == app->new_start, AR_COLOR_PURPLE);
}

static void refresh_mode(life_app_t *app)
{
    for (int i = LIFE_SOLO; i <= LIFE_EACH; i++) {
        if (app->mode_card[i] == NULL) continue;
        light(app->mode_card[i], i == app->mode, AR_COLOR_PURPLE);
        lv_obj_set_style_border_width(app->mode_card[i], i == app->mode ? 3 : 0, 0);
    }
}

static void time_text(uint32_t seconds, char *text, size_t size)
{
    int minutes = (int)(seconds / 60);

    if (minutes < 60) lv_snprintf(text, size, "%d:%02d", minutes, (int)(seconds % 60));
    else lv_snprintf(text, size, "%d:%02d:%02d", minutes / 60, minutes % 60, (int)(seconds % 60));
}

static void refresh_stats(life_app_t *app)
{
    char text[16];

    time_text(app->times.total, text, sizeof(text));
    life_set_text(app->life, text);
    for (int i = 0; i < app->game.now.players; i++) {
        time_text(app->times.turn[i], text, sizeof(text));
        life_set_text(app->row_value[i], text);
    }
}

void life_refresh(life_app_t *app)
{
    switch (app->page) {
    case PAGE_TABLE: life_table_refresh(app); break;
    case PAGE_PLAYER: refresh_player(app); break;
    case PAGE_COUNTERS:
    case PAGE_MARKS:
    case PAGE_MANA: refresh_rows(app); break;
    case PAGE_SEAT: life_seat_refresh(app); break;
    case PAGE_TEXT: life_text_refresh(app); break;
    case PAGE_ATTACK: refresh_attack(app); break;
    case PAGE_STATS: refresh_stats(app); break;
    case PAGE_MODE: refresh_mode(app); break;
    case PAGE_NEW: refresh_new(app); break;
    case PAGE_MINE: life_mine_refresh(app); break;
    case PAGE_ROOM_CODE: life_code_refresh(app); break;
    case PAGE_SEATING: life_seating_refresh(app); break;
    case PAGE_OVER: life_over_refresh(app); break;
    case PAGE_EXACT: life_exact_refresh(app); break;
    case PAGE_RULES: life_rules_refresh(app); break;
    case PAGE_ADJUST: refresh_adjust(app); break;
    case PAGE_PEOPLE:
    case PAGE_PERSON:
    case PAGE_SCORES:
    case PAGE_GRAPH:
    case PAGE_PAST:
    case PAGE_ROOM:
    case PAGE_DECKS:
    case PAGE_DECK:
    case PAGE_MENU:
    case PAGE_LEAVE:
    case PAGE_DICE:
    case PAGE_HISTORY: break;
    }
}

/* ---------- moves ---------- */

/* The game is in another device: this one only asks. */
static bool is_guest(const life_app_t *app)
{
    return app->room.role == LIFE_ROOM_GUEST;
}

void life_change(ar_app_context_t *context, int player, life_what_t what, int amount)
{
    life_app_t *app = ar_app_data(context);

    if (app->move_left_ms == 0 || app->move_player != player || app->move_what != what) {
        life_begin_move(&app->game);
        app->move_player = player;
        app->move_what = what;
    }
    app->move_left_ms = LIFE_MOVE_MS;
    app->begins_left_ms = 0;
    life_add(&app->game, LV_MAX(player, 0), what, amount);
    life_save(context);
}

void life_turn_value(ar_app_context_t *context, life_what_t what, int amount)
{
    life_app_t *app = ar_app_data(context);

    if (is_guest(app)) {
        life_room_ask_add(context, what, amount);
        return;
    }
    life_change(context, app->player, what, amount);
    life_refresh(app);
}

/* A change that is a move by itself. */
static void begin_single_move(life_app_t *app)
{
    app->move_left_ms = 0;
    life_begin_move(&app->game);
}

void life_undo_move(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    app->move_left_ms = 0;
    if (!life_undo(&app->game)) return;
    if (app->player >= app->game.now.players) app->player = LIFE_NOBODY;
    life_save(context);
}

static void on_tick(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    if (app->game.now.players > 0 && (app->second_ms += TICK_MS) >= 1000) {
        app->second_ms -= 1000;
        life_clock_second(app);
        life_graph_second(context);
        if (app->page == PAGE_STATS) refresh_stats(app);
        if (app->page == PAGE_TABLE) life_table_refresh_clock(app);
        if (app->page == PAGE_MINE) life_mine_refresh_clock(app);
    }
    /* What was shown for a moment goes away. */
    bool move_ends = app->move_left_ms > 0 && (app->move_left_ms -= TICK_MS) <= 0;
    bool begins_ends = app->begins_left_ms > 0 && (app->begins_left_ms -= TICK_MS) <= 0;
    if (move_ends) app->move_left_ms = 0;
    if (begins_ends) app->begins_left_ms = 0;
    bool passed_ends = app->passed_left_ms > 0 && (app->passed_left_ms -= TICK_MS) <= 0;
    if (passed_ends) app->passed_left_ms = 0;
    if (move_ends || begins_ends || passed_ends) life_refresh(app);
    life_end_work(context, TICK_MS);
    /* The table was only there for the draw of who begins. */
    bool touched = app->page == PAGE_TABLE && (lv_obj_has_state(app->table, LV_STATE_PRESSED) || lv_obj_has_state(app->hub, LV_STATE_PRESSED));
    if (app->page == PAGE_TABLE && life_shows_one(app) && app->spin_left == 0 && app->begins_left_ms == 0 && !touched) {
        life_open_page(context, PAGE_TABLE);
    }
}

/* Lights the players in turn and stops at the one already drawn. */
static void on_spin(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    if (app->spin_left == 0) return;
    app->spin_left--;
    if (app->spin_left == 0) {
        app->begins_left_ms = LIFE_BEGINS_MS;
        ar_app_sound(1200, 40);
    }
    if (app->page == PAGE_TABLE) life_table_refresh(app);
}

/* ---------- buttons ---------- */

int life_index_of(lv_event_t *event)
{
    return (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(event));
}

static void on_table(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_TABLE); }
static void on_menu(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MENU); }
static void on_counters(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_COUNTERS); }
static void on_player(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_PLAYER); }
static void on_stats(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_STATS); }
static void on_mana(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MANA); }
static void on_history(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_HISTORY); }
static void on_dice(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_DICE); }
void life_edit_seat(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->seat_back = PAGE_PLAYER;
    life_open_page(context, PAGE_SEAT);
}

static void on_rules(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->rules_back = app->page;
    life_open_page(context, PAGE_RULES);
}

static void on_pause(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->paused = !app->paused;
    life_open_page(context, PAGE_TABLE);
}

static void on_room(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->room.leave_armed = false;
    app->room.choosing = false;
    life_open_page(context, PAGE_ROOM);
}

/* The host sets up the next one with who is there. */
static void on_next_in_room(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->room.leave_armed = false;
    app->room.choosing = true;
    life_open_page(context, PAGE_ROOM);
}

static void on_leave(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_LEAVE); }
static void on_exit_app(lv_event_t *event) { ar_app_exit(lv_event_get_user_data(event)); }

/* What ends a game that already has a winner. */
static void record_winner(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);
    int winner = life_winner(&app->game.now);

    if (winner != LIFE_NOBODY) life_record(context, winner + 1);
}

/* Without a game, the app opens at the choice of a new one. Names, colours and
 * decks stay. */
static void on_end_game(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    record_winner(context);
    memset(&app->game, 0, sizeof(app->game));
    memset(&app->times, 0, sizeof(app->times));
    life_save(context);
    ar_app_exit(context);
}

void life_undo_here(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    int players = app->game.now.players;

    life_undo_move(context);
    /* An undone new game may have other seats. */
    if (app->player == LIFE_NOBODY || app->game.now.players != players) life_open_page(context, PAGE_TABLE);
    else if (app->page == PAGE_MINE) life_open_page(context, PAGE_MINE);  /* it may be the turn of someone else */
    else life_refresh(app);
}

static void on_undo_from_menu(lv_event_t *event)
{
    life_undo_move(lv_event_get_user_data(event));
    on_table(event);
}

void life_apply_pass(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    app->begins_left_ms = 0;
    app->paused = false;
    life_pass_turn(&app->game);
    life_clock_restart(app);
    life_save(context);
}

void life_apply_day(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    app->game.now.day = (uint8_t)((app->game.now.day + 1) % 3);
    life_save(context);
}

void life_pass(ar_app_context_t *context)
{
    if (is_guest(ar_app_data(context))) life_room_ask_pass(context);
    else life_apply_pass(context);
    life_open_page(context, PAGE_TABLE);
}

static void on_pass_turn(lv_event_t *event) { life_pass(lv_event_get_user_data(event)); }

static void on_day(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);

    if (is_guest(ar_app_data(context))) {
        life_room_ask_day(context);
        life_open_page(context, PAGE_TABLE);
        return;
    }
    life_apply_day(context);
    life_open_page(context, PAGE_MENU);
}

static void open_seating(ar_app_context_t *context, bool begins)
{
    life_app_t *app = ar_app_data(context);

    app->seating_begins = begins;
    app->seating_turned = app->seats_turned;
    app->seating_reversed = app->game.now.reversed;
    app->seating_pairs = app->game.now.pairs;
    app->seating_one = app->one_life;
    life_open_page(context, PAGE_SEATING);
}

static void on_seats(lv_event_t *event) { open_seating(lv_event_get_user_data(event), false); }

/* A new game takes these only when it begins; one in progress, at once. */
static void turn_seats(ar_app_context_t *context, int detents)
{
    life_app_t *app = ar_app_data(context);
    int players = app->seating_begins ? app->new_players : app->game.now.players;

    app->seating_turned = ((app->seating_turned + detents) % players + players) % players;
    if (!app->seating_begins) {
        /* Whoever reads this page did not move, but is someone else now. */
        if (app->menu_player >= 0) app->menu_player = ((app->menu_player - detents) % players + players) % players;
        app->seats_turned = app->seating_turned;
        ar_app_save(context, KEY_TURNED, app->seats_turned);
    }
    life_seating_turn(app, detents);
}

static void on_seating_direction(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->seating_reversed = !app->seating_reversed;
    if (!app->seating_begins) {
        begin_single_move(app);
        app->game.now.reversed = app->seating_reversed;
        life_save(context);
    }
    life_open_page(context, PAGE_SEATING);
}

static void on_seating_pairs(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->seating_pairs = !app->seating_pairs;
    if (!app->seating_begins) {
        begin_single_move(app);
        app->game.now.pairs = app->seating_pairs;
        life_save(context);
    }
    life_open_page(context, PAGE_SEATING);
}

static void on_direction(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    app->game.now.reversed = !app->game.now.reversed;
    life_save(context);
    life_open_page(context, PAGE_MENU);
}

/* How the person likes to read, not part of the game: nothing to undo. */
static void on_face(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->face_players = !app->face_players;
    ar_app_save(context, KEY_FACE, app->face_players);
    life_open_page(context, PAGE_MENU);
}

static void on_new(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->new_players = app->game.now.players;
    app->new_start = app->game.now.start;
    life_open_page(context, PAGE_MODE);
}

static void on_choose_mode(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    app->mode = life_index_of(event);
    life_refresh(app);
}

static void on_mode_chosen(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    ar_app_save(context, KEY_MODE, app->mode);
    if (app->mode == LIFE_EACH) {
        on_room(event);
        return;
    }
    if (app->mode == LIFE_SOLO) app->new_players = 1;
    else if (app->new_players < 2) app->new_players = DEFAULT_PLAYERS;
    life_open_page(context, PAGE_NEW);
}

static void on_back_to_mode(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MODE); }

static void on_choose_players(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    app->new_players = life_index_of(event);
    life_refresh(app);
}

static void on_choose_start(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    app->new_start = life_index_of(event);
    life_refresh(app);
}

/* What is around a game that was just made. */
static void game_begins(life_app_t *app)
{
    app->move_left_ms = 0;
    app->player = LIFE_NOBODY;
    memset(&app->times, 0, sizeof(app->times));
    life_graph_restart(app);
    app->second_ms = 0;
    /* There are cards to shuffle first: a limit waits for a tap on the centre. */
    app->paused = life_clock_limited(app);
    life_clock_restart(app);
}

static void begin_game(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    life_new_game(&app->game, app->new_players, app->new_start, ar_app_random(app->new_players));
    life_use_rules(&app->game, &app->setup.rules);
    game_begins(app);
    app->spin_left = life_alone(app) ? 0 : SPIN_ROUNDS * app->new_players;
}

static void on_begin(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (app->new_players > 1) {
        open_seating(context, true);
        return;
    }
    record_winner(context);
    begin_game(context);
    life_save(context);
    life_open_page(context, PAGE_TABLE);
}

/* A tap only chooses. In a game in progress it already counts. */
static void on_choose_seating(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->seating_one = life_index_of(event) == LIFE_ONE_LIFE;
    if (!app->seating_begins) {
        app->one_life = app->seating_one;
        ar_app_save(context, KEY_ONE_LIFE, app->one_life);
    }
    life_refresh(app);
}

static void on_begin_seated(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    life_state_t *now = &app->game.now;

    record_winner(context);
    begin_game(context);
    if (now->players == 4) now->pairs = app->seating_pairs;
    now->reversed = app->seating_reversed;
    app->seats_turned = app->seating_turned;
    app->one_life = app->seating_one;
    ar_app_save(context, KEY_TURNED, app->seats_turned);
    ar_app_save(context, KEY_ONE_LIFE, app->one_life);
    life_save(context);
    life_open_page(context, PAGE_TABLE);
}

/* From the menu: the winner so far, or whoever has more life. */
static void on_over(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    int best = life_winner(now);

    for (int i = 0; best == LIFE_NOBODY && i < now->players; i++) {
        bool ahead = life_outcome(now, i) == LIFE_ALIVE;
        for (int other = 0; other < now->players; other++) ahead &= other == i || now->life[other] < now->life[i];
        if (ahead) best = i;
    }
    app->over_winner = best + 1;
    life_open_page(context, PAGE_OVER);
}

/* The same people, places and first life. In a match of two the loser begins. */
static void on_again(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    const life_state_t *now = &app->game.now;
    bool two = now->players == 2 && app->over_winner > 0;
    bool drawn = !app->setup.in_order && !(two && now->rules.best_of > 1);
    int first = drawn ? ar_app_random(now->players) : two ? 2 - app->over_winner : (now->first_player + 1) % now->players;

    life_record(context, app->over_winner);
    life_next_game(&app->game, app->over_winner, first);
    game_begins(app);
    app->spin_left = drawn ? SPIN_ROUNDS * now->players : 0;
    app->begins_left_ms = drawn ? 0 : LIFE_BEGINS_MS;
    life_save(context);
    life_open_page(context, PAGE_TABLE);
}

static void on_leave_seating(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_NEW); }

/* A tap adds one, or changes yes and no, and leaves the row to the knob. */
static void on_row(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    int row = life_index_of(event);
    life_what_t what = app->row_what[row];

    app->focus = ar_ui_list_knob(app->list, app->focus, row - app->focus);
    if (life_is_yes_or_no(what)) life_turn_value(context, what, life_get(&app->game.now, app->player, what) ? -1 : 1);
    else life_turn_value(context, what, 1);
}

static void on_clear_mana(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    memset(app->game.now.mana, 0, sizeof(app->game.now.mana));
    life_save(context);
    life_refresh(app);
}

void life_start_attack(ar_app_context_t *context, int target)
{
    life_app_t *app = ar_app_data(context);

    /* The next one still in the game, to start with. */
    for (int i = 1; target == LIFE_NOBODY && i < app->game.now.players; i++) {
        int next = (app->player + i) % app->game.now.players;
        if (life_outcome(&app->game.now, next) == LIFE_ALIVE) target = next;
    }
    if (target == LIFE_NOBODY) target = (app->player + 1) % app->game.now.players;
    app->attack_from = app->player;
    app->attack_targets = 1u << target;
    life_open_page(context, PAGE_ATTACK);
}

static void on_attack(lv_event_t *event) { life_start_attack(lv_event_get_user_data(event), LIFE_NOBODY); }

static void on_target(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    unsigned targets = app->attack_targets ^ 1u << life_index_of(event);

    if (targets != 0) app->attack_targets = targets;
    /* With only one there is nothing to tell a drain from the other. */
    if ((app->attack_targets & (app->attack_targets - 1)) == 0 && (app->attack_kind & LIFE_ATTACK_DRAIN)) {
        app->attack_kind ^= LIFE_ATTACK_DRAIN | LIFE_ATTACK_LIFELINK;
    }
    life_refresh(app);
}

static void on_kind(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    unsigned kind = 1u << life_index_of(event);
    bool many = (app->attack_targets & (app->attack_targets - 1)) != 0;

    if (app->attack_amount < 0) return;
    if (app->attack_kind & LIFE_ATTACK_DRAIN && kind == LIFE_ATTACK_LIFELINK) app->attack_kind &= ~LIFE_ATTACK_DRAIN;
    else if (app->attack_kind & kind && kind == LIFE_ATTACK_LIFELINK && many) app->attack_kind ^= LIFE_ATTACK_LIFELINK | LIFE_ATTACK_DRAIN;
    else app->attack_kind ^= kind;
    life_refresh(app);
}

void life_apply_attack(ar_app_context_t *context, int from, unsigned targets, int amount, unsigned kind)
{
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    life_attack(&app->game, from, targets, amount, kind);
    /* Shows the change of everyone, but the next turn of the knob is a new move. */
    app->move_left_ms = LIFE_MOVE_MS;
    app->move_player = LIFE_NOBODY;
    life_save(context);
}

void life_set_exact(ar_app_context_t *context, int player, int life)
{
    life_app_t *app = ar_app_data(context);

    begin_single_move(app);
    life_add(&app->game, player, LIFE_TOTAL, life - app->game.now.life[player]);
    app->move_left_ms = LIFE_MOVE_MS;
    app->move_player = LIFE_NOBODY;
    life_save(context);
}

static void on_exact(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_EXACT); }
static void on_scores(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_SCORES); }
static void on_past(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_PAST); }

static void on_apply(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->player = app->attack_from;
    if (is_guest(app)) life_room_ask_attack(context, app->attack_targets, app->attack_amount, kind_now(app));
    else life_apply_attack(context, app->attack_from, app->attack_targets, app->attack_amount, kind_now(app));
    life_open_page(context, PAGE_TABLE);
}

/* The page is turned to whoever opened it, when there is a table around it. */
static int page_facing(const life_app_t *app)
{
    int reader;

    if (life_in_room(app)) return 0;
    switch (app->page) {
    case PAGE_ROOM:
    case PAGE_ROOM_CODE:
    case PAGE_TABLE: return 0;
    case PAGE_MANA:
    case PAGE_MENU:
    case PAGE_HISTORY:
    case PAGE_STATS:
    case PAGE_MODE:
    case PAGE_NEW:
    case PAGE_LEAVE:
    case PAGE_DICE:
    case PAGE_OVER:
    case PAGE_PAST:
    case PAGE_RULES:
    case PAGE_SCORES:
    case PAGE_GRAPH:
    case PAGE_SEATING: reader = app->menu_player; break;
    case PAGE_TEXT: reader = app->text_back == PAGE_PERSON && app->person_back == PAGE_SCORES ? app->menu_player : app->player; break;
    case PAGE_PERSON: reader = app->person_back == PAGE_SCORES ? app->menu_player : app->player; break;
    default: reader = app->player; break;
    }
    if (!app->face_players || app->game.now.players < 2 || reader < 0 || reader >= app->game.now.players) return 0;
    return life_facing(life_places(app), reader);
}

/* What is right for the person reading, as the display sees it. */
static lv_dir_t reading_right(int facing)
{
    static const lv_dir_t directions[] = {LV_DIR_RIGHT, LV_DIR_BOTTOM, LV_DIR_LEFT, LV_DIR_TOP};
    return directions[(facing + 45) / 90 % 4];
}

/* On the table a drag is an attack. On the other pages the usual swipe goes
 * back to the table, and the rest still belongs to the system. */
static void on_page_gesture(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    lv_indev_t *indev = lv_indev_active();

    if (app->page == PAGE_TABLE || indev == NULL) return;
    lv_dir_t direction = lv_indev_get_gesture_dir(indev);
    lv_dir_t back = reading_right(page_facing(app));
    if (direction == back && !(life_alone(app) && app->page == PAGE_MINE)) {
        lv_indev_wait_release(indev);
        life_open_page(context, app->page == PAGE_MINE ? PAGE_MENU : PAGE_TABLE);
    } else if (direction != LV_DIR_RIGHT || back == LV_DIR_RIGHT) {
        /* On a turned page that swipe is not "back" for who reads it, so it
         * does not leave the app. */
        lv_obj_send_event(ar_app_root(context), LV_EVENT_GESTURE, NULL);
    }
}

/* ---------- pages ---------- */

lv_obj_t *life_add_bottom(ar_app_context_t *context, lv_obj_t *box, const char *left, lv_event_cb_t on_left,
                          const char *right, lv_event_cb_t on_right)
{
    lv_obj_t *first = ar_ui_pill(box, 96, left, on_left, context);
    lv_obj_align(first, LV_ALIGN_BOTTOM_MID, -52, -34);
    lv_obj_align(ar_ui_pill(box, 96, right, on_right, context), LV_ALIGN_BOTTOM_MID, 52, -34);
    return lv_obj_get_child(first, 0);
}

void life_add_done(ar_app_context_t *context, lv_obj_t *box, const char *text, lv_event_cb_t on_clicked)
{
    lv_obj_align(ar_ui_pill(box, 112, text, on_clicked, context), LV_ALIGN_BOTTOM_MID, 0, -30);
}

/* An icon with its name below, three per line in a list. */
#define TILE_WIDTH 84
#define TILE_HEIGHT 62

static lv_obj_t *add_tile(lv_obj_t *box, const char *icon, uint32_t color, const char *name, lv_event_cb_t on_clicked,
                          ar_app_context_t *context)
{
    lv_obj_t *tile = ar_ui_list_row(box, on_clicked, context);

    lv_obj_set_size(tile, TILE_WIDTH, TILE_HEIGHT);
    lv_obj_set_style_radius(tile, 16, 0);
    lv_obj_align(ar_ui_label(tile, icon, &ar_icons_24, color), LV_ALIGN_TOP_MID, 0, 7);
    lv_obj_align(ar_ui_label(tile, name, &ar_font_16, on_clicked != NULL ? AR_COLOR_TEXT : AR_COLOR_DISABLED), LV_ALIGN_BOTTOM_MID, 0, -5);
    return tile;
}

/* A pill that carries a number to its callback. */
static lv_obj_t *add_choice(ar_app_context_t *context, lv_obj_t *box, const char *text, int value, int x, int y, int width,
                            lv_event_cb_t on_chosen)
{
    lv_obj_t *button = ar_ui_pill(box, width, text, on_chosen, context);

    lv_obj_set_user_data(button, (void *)(intptr_t)value);
    lv_obj_align(button, LV_ALIGN_CENTER, x, y);
    return button;
}

static lv_obj_t *add_number_choice(ar_app_context_t *context, lv_obj_t *box, int value, int x, int y, int width, lv_event_cb_t on_chosen)
{
    char text[8];

    lv_snprintf(text, sizeof(text), "%d", value);
    lv_obj_t *button = add_choice(context, box, text, value, x, y, width, on_chosen);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), &ar_font_22, 0);
    return button;
}

static void build_player(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    lv_color_t color = life_text_color(app, app->player);
    lv_obj_t *tiles = ar_ui_box(box, 3 * TILE_WIDTH + 2 * 6, TILE_HEIGHT);

    app->arc = ar_ui_edge_arc(box, 0, app->game.now.start, 0);
    lv_obj_set_style_arc_color(app->arc, color, LV_PART_INDICATOR);
    app->title = ar_ui_title(box, life_seat_long(app, app->player));
    lv_obj_set_style_text_color(app->title, color, 0);
    if (life_deck_of(app, app->player) != NULL) {
        const char *commander = life_commander_of(app, app->player);
        lv_obj_align(app->title, LV_ALIGN_TOP_MID, 0, 26);
        lv_obj_align(ar_ui_label(box, commander != NULL ? commander : life_deck_of(app, app->player), &ar_font_16, AR_COLOR_MUTED),
                     LV_ALIGN_TOP_MID, 0, 54);
    }
    app->life = ar_ui_label(box, "", &ar_font_112, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, -54);
    lv_obj_set_clickable(app->life, true);
    lv_obj_add_event_cb(app->life, on_exact, LV_EVENT_CLICKED, context);
    app->note = ar_ui_label(box, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_align(app->note, LV_ALIGN_CENTER, 0, 13);
    lv_obj_align(tiles, LV_ALIGN_CENTER, 0, 64);
    lv_obj_set_flex_flow(tiles, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tiles, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tiles, 6, 0);
    add_tile(tiles, AR_ICON_SKULL, 0x3DDC84, "Contad.", on_counters, context);
    add_tile(tiles, AR_ICON_TARGET, 0xFF6B6B, "Atacar", on_attack, context);
    add_tile(tiles, AR_ICON_PEOPLE, 0x4FC3F7, "Editar", life_edit_seat, context);
    app->undo = life_add_bottom(context, box, "Desfazer", life_undo_here, back_name(app), on_table);
}

void life_start_list(life_app_t *app, lv_obj_t *box, const char *title)
{
    app->title = ar_ui_title(box, title);
    app->list = ar_ui_list(box);
    lv_obj_set_style_pad_row(app->list, 2, 0);  /* four rows at a time */
    app->row_count = 0;
    app->focus = -1;
}

static void start_grid(life_app_t *app, lv_obj_t *box)
{
    life_start_list(app, box, "");
    lv_obj_set_flex_flow(app->list, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(app->list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(app->list, 6, 0);
    lv_obj_set_style_pad_column(app->list, 6, 0);
}

/* A row or a tile whose value the knob changes. */
static void add_value(life_app_t *app, lv_obj_t *row, life_what_t what, lv_align_t align, int x, int y)
{
    int index = app->row_count++;

    lv_obj_set_user_data(row, (void *)(intptr_t)index);
    app->row_what[index] = what;
    app->row_value[index] = ar_ui_label(row, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(app->row_value[index], align, x, y);
}

static void add_counter(ar_app_context_t *context, life_what_t what)
{
    life_app_t *app = ar_app_data(context);
    char name[16];

    lv_snprintf(name, sizeof(name), "%s", looks[what].name);
    if (what < LIFE_POISON) {
        char tag[LIFE_TAG_SIZE];
        life_seat_tag(app, what - LIFE_COMMANDER, tag);
        lv_snprintf(name, sizeof(name), "Cmd %s", tag);
    }
    lv_obj_t *tile = add_tile(app->list, looks[what].icon, 0, name, on_row, context);

    lv_obj_set_style_text_color(lv_obj_get_child(tile, 0), life_mark_color(app, what), 0);
    lv_obj_align(lv_obj_get_child(tile, 0), LV_ALIGN_TOP_MID, -18, 7);
    add_value(app, tile, what, LV_ALIGN_TOP_MID, 18, 6);
    if (life_is_yes_or_no(what)) {
        lv_obj_set_style_text_font(app->row_value[app->row_count - 1], &ar_font_16, 0);
        lv_obj_align(app->row_value[app->row_count - 1], LV_ALIGN_TOP_MID, 20, 10);
    }
}

static void build_counters(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    /* Someone playing alone with the device still has opponents. */
    int opponents = life_alone(app) ? LIFE_PLAYERS_MAX : app->game.now.players;

    start_grid(app, box);
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    for (int from = 0; from < opponents; from++) {
        if (from != app->player) add_counter(context, (life_what_t)(LIFE_COMMANDER + from));
    }
    for (int what = LIFE_POISON; what < LIFE_MANA; what++) add_counter(context, (life_what_t)what);
    app->focus = ar_ui_list_knob(app->list, -1, 1);
    life_add_done(context, box, "Pronto", on_player);
}

static void add_value_row(ar_app_context_t *context, const char *icon, lv_color_t color, life_what_t what)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *row = ar_ui_list_row(app->list, on_row, context);
    lv_obj_t *mark = ar_ui_label(row, icon, &ar_icons_24, 0);

    lv_obj_set_style_text_color(mark, color, 0);
    lv_obj_align(mark, LV_ALIGN_LEFT_MID, 22, 0);
    char words[32];
    mark_name(app, what, words, sizeof(words));
    lv_obj_t *name = ar_ui_label(row, words, &ar_font_16, AR_COLOR_TEXT);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_size(name, 136, 20);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 60, 0);
    add_value(app, row, what, LV_ALIGN_RIGHT_MID, -24, 0);
}

/* Only what the player has: what did not fit on the table. */
static void build_marks(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    life_what_t marks[LIFE_MANA];
    int count = life_marks(&app->game.now, app->player, marks, LIFE_MANA);

    life_start_list(app, box, "");
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    for (int i = 0; i < count; i++) add_value_row(context, looks[marks[i]].icon, life_mark_color(app, marks[i]), marks[i]);
    app->focus = ar_ui_list_knob(app->list, -1, 1);
    life_add_bottom(context, box, "Todos", on_counters, back_name(app), on_table);
}

static void build_mana(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);

    life_start_list(app, box, "Mana");
    for (int i = 0; i < LIFE_MANA_COLORS; i++) add_value_row(context, AR_ICON_DROP, lv_color_hex(mana_colors[i]), (life_what_t)(LIFE_MANA + i));
    app->focus = ar_ui_list_knob(app->list, -1, 1);
    life_add_bottom(context, box, "Zerar", on_clear_mana, "Pronto", on_table);
}

static void on_adjust_step(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    int amount = life_step_of(app, event, HELD_STEP);

    if (amount != 0) life_turn_value(context, app->adjusted, amount);
}

static void on_marks(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MARKS); }

/* One counter, large, for who only wants to correct it. */
static void build_adjust(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    life_what_t what = app->adjusted;
    char words[32];
    lv_obj_t *icon = ar_ui_label(box, looks[what].icon, &ar_icons_36, 0);

    app->title = ar_ui_title(box, "");
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    lv_obj_set_style_text_color(icon, life_mark_color(app, what), 0);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -82);
    mark_name(app, what, words, sizeof(words));
    lv_obj_align(ar_ui_label(box, words, &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -42);
    app->life = ar_ui_label(box, "", &ar_font_72, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, 28);
    life_add_step(context, box, -1, -96, 28, on_adjust_step);
    life_add_step(context, box, 1, 96, 28, on_adjust_step);
    life_add_bottom(context, box, "Todos", on_marks, back_name(app), on_table);
}

static void on_attack_step(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    int amount = life_step_of(app, event, HELD_STEP);

    if (amount == 0) return;
    turn_attack(app, amount);
    life_refresh(app);
}

static void build_attack(ar_app_context_t *context, lv_obj_t *box)
{
    static const struct { const char *icon; uint32_t color; const char *name; } kinds[] = {
        {AR_ICON_FIST, AR_COLOR_YELLOW, "Cmd"}, {AR_ICON_SKULL, 0x3DDC84, "Veneno"}, {AR_ICON_HEART, 0xFF6B6B, "Vínculo"},
    };
    life_app_t *app = ar_app_data(context);
    int players = app->game.now.players;
    int column = 0;

    app->attack_amount = 1;
    /* On one player, in a game that begins as those of commanders do. */
    bool one = (app->attack_targets & (app->attack_targets - 1)) == 0;
    app->attack_kind = one && app->game.now.start >= COMMANDER_START && !app->setup.plain_attack ? LIFE_ATTACK_COMMANDER : 0;
    app->title = ar_ui_title(box, "");
    lv_label_set_text_fmt(app->title, "%s ataca", life_seat_long(app, app->attack_from));
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->attack_from), 0);
    memset(app->choice, 0, sizeof(app->choice));
    for (int i = 0; i < players; i++) {
        if (i == app->attack_from) continue;
        app->choice[i] = add_choice(context, box, life_seat_short(app, i), i, column++ * 90 - (players - 2) * 45, -80, 86, on_target);
        lv_obj_t *name = lv_obj_get_child(app->choice[i], 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(name, 78, 20);
    }
    app->life = ar_ui_label(box, "", &ar_font_72, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, -26);
    life_add_step(context, box, -1, -106, -26, on_attack_step);
    life_add_step(context, box, 1, 106, -26, on_attack_step);
    app->note = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->note, LV_ALIGN_CENTER, 0, 13);
    for (int i = 0; i < 3; i++) {
        app->option[i] = add_tile(box, kinds[i].icon, kinds[i].color, kinds[i].name, on_kind, context);
        lv_obj_set_user_data(app->option[i], (void *)(intptr_t)i);
        lv_obj_align(app->option[i], LV_ALIGN_CENTER, (i - 1) * 92, 58);
    }
    life_add_bottom(context, box, "Cancelar", on_table, "Aplicar", on_apply);
}

/* Actions with icons. The first nine are on the display at once. */
static void build_menu(ar_app_context_t *context, lv_obj_t *box)
{
    static const struct { const char *icon; uint32_t color; const char *name; } days[] = {
        {AR_ICON_SUN, AR_COLOR_MUTED, "Sem dia"}, {AR_ICON_SUN, AR_COLOR_YELLOW, "Dia"}, {AR_ICON_MOON, 0x8FA8FF, "Noite"},
    };
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    int minutes = (int)(app->times.total / 60);
    bool can_undo = life_can_undo(&app->game);
    bool in_room = life_in_room(app);
    bool can_pass = !is_guest(app) || now->turn_player == app->room.seat;

    start_grid(app, box);
    lv_label_set_text_fmt(app->title, "Vez %d • %d:%02d", now->turn, minutes / 60, minutes % 60);
    if (!life_alone(app)) lv_obj_set_style_text_color(app->title, life_text_color(app, now->turn_player), 0);
    add_tile(app->list, AR_ICON_NEXT, can_pass ? AR_COLOR_GREEN : AR_COLOR_DISABLED, "Passar", can_pass ? on_pass_turn : NULL, context);
    if (!is_guest(app)) add_tile(app->list, AR_ICON_UNDO, can_undo ? 0xFF9F40 : AR_COLOR_DISABLED, "Desfazer", can_undo ? on_undo_from_menu : NULL, context);
    add_tile(app->list, AR_ICON_DICE, 0x38D0F6, "Dados", on_dice, context);
    if (!is_guest(app)) add_tile(app->list, AR_ICON_HISTORY, 0x4FC3F7, "Histórico", on_history, context);
    add_tile(app->list, AR_ICON_TROPHY, AR_COLOR_YELLOW, "Resumo", on_stats, context);
    if (!in_room) add_tile(app->list, AR_ICON_CHART, AR_COLOR_GREEN, "Gráfico", life_open_graph, context);
    if (!in_room) add_tile(app->list, AR_ICON_DROP, 0x4FC3F7, "Mana", on_mana, context);
    add_tile(app->list, days[now->day].icon, days[now->day].color, days[now->day].name, on_day, context);
    if (in_room) {
        if (!is_guest(app)) add_tile(app->list, AR_ICON_PEOPLE, AR_COLOR_GREEN, "Nova", on_next_in_room, context);
        add_tile(app->list, AR_ICON_EXIT, 0xFF6B6B, "Sala", on_room, context);
        life_add_done(context, box, "Pronto", on_table);
        return;
    }
    if (!life_alone(app)) add_tile(app->list, AR_ICON_STAR, AR_COLOR_YELLOW, "Placar", on_scores, context);
    add_tile(app->list, app->paused ? AR_ICON_PLAY : AR_ICON_PAUSE, AR_COLOR_YELLOW, app->paused ? "Seguir" : "Pausar", on_pause, context);
    add_tile(app->list, AR_ICON_STOPWATCH, 0x38D0F6, "Regras", on_rules, context);
    if (!life_alone(app)) add_tile(app->list, AR_ICON_GRID, 0xE0C3FF, "Lugares", on_seats, context);
    if (!life_alone(app)) add_tile(app->list, AR_ICON_CYCLE, 0xE0C3FF, now->reversed ? "Anti-hor." : "Horário", on_direction, context);
    if (!life_alone(app)) add_tile(app->list, AR_ICON_CYCLE, 0xE0C3FF, app->face_players ? "Vira: sim" : "Vira: não", on_face, context);
    if (!life_alone(app)) add_tile(app->list, AR_ICON_FLAG, 0xFF6B6B, "Fim", on_over, context);
    add_tile(app->list, AR_ICON_PEOPLE, AR_COLOR_GREEN, "Nova", on_new, context);
    if (ar_app_room_available(context)) add_tile(app->list, AR_ICON_CHAT, 0x4FC3F7, "Sala", on_room, context);
    add_tile(app->list, AR_ICON_EXIT, 0xFF6B6B, "Sair", on_leave, context);
    life_add_done(context, box, back_name(app), on_table);
}

static void on_dice_landed(void) { ar_app_sound(1200, 40); }

/* The game goes on behind it, and the result changes nothing in it. */
static void build_dice(ar_app_context_t *context, lv_obj_t *box, int facing)
{
    life_app_t *app = ar_app_data(context);
    const ar_dice_setup_t setup = {
        .die = (int)ar_app_load(context, KEY_DIE, AR_DICE_USUAL),
        .facing = facing,
        .random = ar_app_random,
        .landed = on_dice_landed,
    };

    app->dice = ar_dice_create(box, &setup);
    lv_obj_t *words = app->dice != NULL ? ar_dice_words(app->dice) : box;
    lv_obj_align(ar_ui_pill(words, 112, back_name(app), on_table, context), LV_ALIGN_BOTTOM_MID, 0, -14);
}

static void build_leave(ar_app_context_t *context, lv_obj_t *box)
{
    ar_ui_title(box, "Sair");
    lv_obj_align(ar_ui_label(box, "E a partida?", &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -76);
    lv_obj_align(ar_ui_pill(box, 220, "Continuar depois", on_exit_app, context), LV_ALIGN_CENTER, 0, -20);
    lv_obj_t *end = ar_ui_pill(box, 220, "Encerrar partida", on_end_game, context);
    lv_obj_set_style_text_color(lv_obj_get_child(end, 0), lv_color_hex(0xFF6B6B), 0);
    lv_obj_align(end, LV_ALIGN_CENTER, 0, 44);
    life_add_done(context, box, "Voltar", on_menu);
}

static void build_history(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_game_t *game = &app->game;
    const char *names[LIFE_PLAYERS_MAX];
    int shown = 0;

    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) names[i] = life_seat_short(app, i);

    life_start_list(app, box, "Histórico");
    for (int i = game->past_count - 1; i >= 0; i--) {
        const life_state_t *after = i + 1 < game->past_count ? &game->past[i + 1] : &game->now;
        char text[128];
        if (memcmp(&game->past[i], after, sizeof(*after)) == 0) continue;
        life_describe(&game->past[i], after, names, text, sizeof(text));
        lv_obj_t *row = ar_ui_list_row(app->list, NULL, NULL);
        lv_obj_t *label = ar_ui_label(row, text, &ar_font_16, AR_COLOR_TEXT);
        /* An attack on everyone takes more than one line. */
        lv_obj_set_width(label, 204);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
        lv_obj_update_layout(label);
        lv_obj_set_height(row, LV_MAX(lv_obj_get_height(row), lv_obj_get_height(label) + 22));
        shown++;
    }
    if (shown == 0) lv_obj_center(ar_ui_label(box, "Nenhuma jogada ainda", &ar_font_16, AR_COLOR_MUTED));
    life_add_done(context, box, "Pronto", on_menu);
}

/* One column per player, whoever has more life first. */
static void build_stats(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    int order[LIFE_PLAYERS_MAX];
    int most = 1;

    for (int i = 0; i < now->players; i++) {
        int place = i;
        for (; place > 0 && now->life[order[place - 1]] < now->life[i]; place--) order[place] = order[place - 1];
        order[place] = i;
        most = LV_MAX(most, now->life[i]);
    }
    app->life = ar_ui_label(box, "", &ar_font_32, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_TOP_MID, 0, 28);
    app->title = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
    if (now->rules.best_of > 1 && !life_in_room(app)) lv_label_set_text_fmt(app->title, "Jogo %d • melhor de %d • vez %d", now->games + 1, now->rules.best_of, now->turn);
    else lv_label_set_text_fmt(app->title, "Vez %d • tempo de cada um", now->turn);
    lv_obj_align(app->title, LV_ALIGN_TOP_MID, 0, 70);
    for (int column = 0; column < now->players; column++) {
        int player = order[column];
        int x = column * 70 - (now->players - 1) * 35;
        int height = LV_MAX(now->life[player] * STATS_BAR_HEIGHT / most, 6);
        lv_obj_t *bar = ar_ui_box(box, 40, height);
        lv_obj_set_style_bg_color(bar, life_outcome(now, player) == LIFE_ALIVE ? life_seat_color(app, player) : lv_color_hex(AR_COLOR_TRACK), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar, 6, 0);
        lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, x, -STATS_BAR_BOTTOM);
        lv_obj_t *life = ar_ui_label(box, "", &ar_font_22, AR_COLOR_TEXT);
        life_set_number(life, now->life[player]);
        lv_obj_align(life, LV_ALIGN_BOTTOM_MID, x, -STATS_BAR_BOTTOM - height - 2);
        lv_obj_t *name = ar_ui_label(box, life_seat_short(app, player), &ar_font_16, 0);
        lv_obj_set_style_text_color(name, life_text_color(app, player), 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(name, 68, 20);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, x, 24 - STATS_BAR_BOTTOM);
        app->row_value[player] = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
        lv_obj_align(app->row_value[player], LV_ALIGN_BOTTOM_MID, x, 44 - STATS_BAR_BOTTOM);
    }
    if (life_in_room(app)) life_add_done(context, box, "Pronto", on_menu);
    else life_add_bottom(context, box, "Partidas", on_past, "Pronto", on_menu);
}

static void build_seating(ar_app_context_t *context, lv_obj_t *box)
{
    const life_app_t *app = ar_app_data(context);
    bool four = (app->seating_begins ? app->new_players : app->game.now.players) == 4;

    life_seating_build(context, box, page_facing(app), on_choose_seating);
    lv_obj_align(ar_ui_pill(box, 96, app->seating_reversed ? "Anti-hor." : "Horário", on_seating_direction, context), LV_ALIGN_CENTER, four ? -66 : 0, 78);
    if (four) lv_obj_align(ar_ui_pill(box, 124, app->seating_pairs ? "Dois por lado" : "Um por lado", on_seating_pairs, context), LV_ALIGN_CENTER, 50, 78);
    if (app->seating_begins) life_add_bottom(context, box, "Voltar", on_leave_seating, "Começar", on_begin_seated);
    else life_add_done(context, box, "Pronto", on_table);
}

static void build_mode(ar_app_context_t *context, lv_obj_t *box)
{
    static const struct { const char *icon, *text; uint32_t color; } modes[] = {
        [LIFE_SOLO] = {AR_ICON_HEART, "Só eu", 0xFF8A80},
        [LIFE_SHARED] = {AR_ICON_GRID, "Todos\nneste", 0xF6C945},
        [LIFE_EACH] = {AR_ICON_PEOPLE, "Cada um\nno seu", 0x4FC3F7},
    };
    life_app_t *app = ar_app_data(context);
    bool has_game = app->game.now.players > 0;
    int count = ar_app_room_available(context) ? 3 : 2;

    app->mode = LV_MIN(app->mode, count - 1);
    app->mode_card[LIFE_EACH] = NULL;
    ar_ui_title(box, "Como vão jogar?");
    for (int i = 0; i < count; i++) {
        lv_obj_t *card = ar_ui_box(box, 108, 128);
        lv_obj_set_style_radius(card, 22, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(card, lv_color_white(), 0);
        lv_obj_set_clickable(card, true);
        lv_obj_set_user_data(card, (void *)(intptr_t)i);
        lv_obj_add_event_cb(card, on_choose_mode, LV_EVENT_CLICKED, context);
        lv_obj_align(card, LV_ALIGN_CENTER, (i * 2 - (count - 1)) * 57, -26);
        lv_obj_align(ar_ui_label(card, modes[i].icon, &ar_icons_36, modes[i].color), LV_ALIGN_CENTER, 0, -24);
        lv_obj_t *text = ar_ui_label(card, modes[i].text, &ar_font_16, AR_COLOR_TEXT);
        lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(text, LV_ALIGN_CENTER, 0, 30);
        app->mode_card[i] = card;
    }
    lv_obj_align(ar_ui_pill(box, 112, "Regras", on_rules, context), LV_ALIGN_CENTER, 0, 70);
    life_add_bottom(context, box, has_game ? back_name(app) : "Voltar", has_game ? on_table : on_exit_app, "Continuar", on_mode_chosen);
}

static void build_new(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    bool solo = app->mode == LIFE_SOLO;

    ar_ui_title(box, "Nova partida");
    memset(app->choice, 0, sizeof(app->choice));
    if (!solo) {
        lv_obj_align(ar_ui_label(box, "Jogadores", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, -84);
        for (int players = 2; players <= LIFE_PLAYERS_MAX; players++) {
            app->choice[players - 1] = add_number_choice(context, box, players, (players - 3) * 84, -48, 76, on_choose_players);
        }
    }
    app->title = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, solo ? -36 : 6);
    for (int i = 0; i < START_CHOICES; i++) {
        app->option[i] = add_number_choice(context, box, start_choices[i], (i - 1) * 84, solo ? 6 : 42, 76, on_choose_start);
    }
    life_add_bottom(context, box, "Voltar", on_back_to_mode, solo ? "Começar" : "Continuar", on_begin);
}

void life_open_page(ar_app_context_t *context, life_page_t page)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *old = app->page_box;

    if (old != NULL) {
        /* This may run inside an event of the old page. */
        lv_obj_set_hidden(old, true);
        lv_obj_delete_async(old);
    }
    if (life_in_room(app) && !app->room.playing) page = PAGE_ROOM;
    else if (life_in_room(app) && (page == PAGE_TABLE || page == PAGE_PLAYER)) page = PAGE_MINE;
    if ((page == PAGE_TABLE || page == PAGE_PLAYER) && life_alone(app)) {
        app->player = 0;
        page = PAGE_MINE;
    }
    if (life_shows_one(app)) {
        /* The draw of who begins still needs everyone. */
        bool own = page == PAGE_PLAYER && app->player == app->game.now.turn_player;
        if (own || (page == PAGE_TABLE && app->spin_left == 0)) page = PAGE_MINE;
        if (page == PAGE_MINE) app->player = app->menu_player = app->game.now.turn_player;
    }
    if (page != PAGE_TABLE) app->spin_left = 0;
    app->page = page;
    app->page_box = ar_ui_box(ar_app_root(context), LIFE_DISPLAY_SIZE, LIFE_DISPLAY_SIZE);
    if (app->game.now.players > 0 || life_in_room(app)) {
        lv_obj_set_clickable(app->page_box, true);  /* so that empty space can be swiped */
        lv_obj_set_gesture_bubble(app->page_box, false);
        lv_obj_add_event_cb(app->page_box, on_page_gesture, LV_EVENT_GESTURE, context);
    }
    switch (page) {
    case PAGE_TABLE: life_table_build(context, app->page_box); break;
    case PAGE_PLAYER: build_player(context, app->page_box); break;
    case PAGE_COUNTERS: build_counters(context, app->page_box); break;
    case PAGE_MARKS: build_marks(context, app->page_box); break;
    case PAGE_SEAT: life_seat_build(context, app->page_box); break;
    case PAGE_TEXT: life_text_build(context, app->page_box); break;
    case PAGE_DECKS: life_decks_build(context, app->page_box); break;
    case PAGE_DECK: life_deck_build(context, app->page_box); break;
    case PAGE_STATS: build_stats(context, app->page_box); break;
    case PAGE_MANA: build_mana(context, app->page_box); break;
    case PAGE_ATTACK: build_attack(context, app->page_box); break;
    case PAGE_MENU: build_menu(context, app->page_box); break;
    case PAGE_HISTORY: build_history(context, app->page_box); break;
    case PAGE_LEAVE: build_leave(context, app->page_box); break;
    case PAGE_DICE: build_dice(context, app->page_box, page_facing(app)); break;
    case PAGE_MODE: build_mode(context, app->page_box); break;
    case PAGE_NEW: build_new(context, app->page_box); break;
    case PAGE_OVER: life_over_build(context, app->page_box, on_table, on_again); break;
    case PAGE_PAST: life_past_build(context, app->page_box); break;
    case PAGE_EXACT: life_exact_build(context, app->page_box); break;
    case PAGE_RULES: life_rules_build(context, app->page_box); break;
    case PAGE_ADJUST: build_adjust(context, app->page_box); break;
    case PAGE_PEOPLE: life_people_build(context, app->page_box); break;
    case PAGE_PERSON: life_person_build(context, app->page_box); break;
    case PAGE_SCORES: life_scores_build(context, app->page_box); break;
    case PAGE_GRAPH: life_graph_build(context, app->page_box); break;
    case PAGE_ROOM: life_room_build(context, app->page_box); break;
    case PAGE_ROOM_CODE: life_code_build(context, app->page_box); break;
    case PAGE_MINE: life_mine_build(context, app->page_box); break;
    case PAGE_SEATING:
        build_seating(context, app->page_box);
        break;
    }
    /* The dice turn by themselves: turning the whole page is slow to draw. */
    if (page_facing(app) != 0 && page != PAGE_DICE) {
        lv_obj_set_style_transform_pivot_x(app->page_box, lv_pct(50), 0);
        lv_obj_set_style_transform_pivot_y(app->page_box, lv_pct(50), 0);
        lv_obj_set_style_transform_rotation(app->page_box, page_facing(app) * 10, 0);
    }
    life_refresh(app);
}

/* ---------- the app ---------- */

static void life_knob(ar_app_context_t *context, int detents)
{
    life_app_t *app = ar_app_data(context);

    switch (app->page) {
    case PAGE_TABLE:
        if (app->player != LIFE_NOBODY && app->spin_left == 0) life_turn_value(context, LIFE_TOTAL, detents);
        break;
    case PAGE_MINE:
    case PAGE_PLAYER: life_turn_value(context, LIFE_TOTAL, detents); break;
    case PAGE_COUNTERS:
    case PAGE_MARKS:
    case PAGE_MANA: life_turn_value(context, app->row_what[app->focus], detents); break;
    case PAGE_SEAT:
        life_set_color(context, ((app->seats.color[app->player] + detents) % LIFE_COLOR_COUNT + LIFE_COLOR_COUNT) % LIFE_COLOR_COUNT);
        break;
    case PAGE_TEXT:
    case PAGE_DECK:
    case PAGE_LEAVE:
    case PAGE_ROOM:
    case PAGE_ROOM_CODE:
    case PAGE_PERSON:
    case PAGE_GRAPH:
    case PAGE_STATS: break;
    case PAGE_SEATING: turn_seats(context, detents); break;
    case PAGE_ATTACK:
        turn_attack(app, detents);
        life_refresh(app);
        break;
    case PAGE_MODE:
        app->mode = LV_CLAMP(LIFE_SOLO, app->mode + detents, ar_app_room_available(context) ? LIFE_EACH : LIFE_SHARED);
        life_refresh(app);
        break;
    case PAGE_NEW:
        app->new_start = LV_CLAMP(1, app->new_start + detents, LIFE_START_MAX);
        life_refresh(app);
        break;
    case PAGE_DICE:
        if (app->dice != NULL) ar_app_save(context, KEY_DIE, ar_dice_turn(app->dice, detents));
        break;
    case PAGE_OVER: life_over_knob(app, detents); break;
    case PAGE_EXACT: life_exact_knob(app, detents); break;
    case PAGE_RULES: life_rules_knob(context, detents); break;
    case PAGE_ADJUST: life_turn_value(context, app->adjusted, detents); break;
    case PAGE_DECKS:
    case PAGE_PEOPLE:
    case PAGE_SCORES:
    case PAGE_MENU:
    case PAGE_PAST:
    case PAGE_HISTORY: app->focus = ar_ui_list_knob(app->list, app->focus, detents); break;
    }
}

static void life_pause(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);
    if (app->game.now.players > 0 && !life_in_room(app)) ar_app_save_data(context, KEY_TIMES, &app->times, sizeof(app->times));
}

static bool life_create(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_state_t *now = &app->game.now;

    app->player = LIFE_NOBODY;
    app->drag_to = LIFE_NOBODY;
    app->told_winner = LIFE_NOBODY;
    app->new_players = DEFAULT_PLAYERS;
    app->new_start = DEFAULT_START;
    app->face_players = ar_app_load(context, KEY_FACE, 1) != 0;
    app->mode = (int)LV_CLAMP(LIFE_SOLO, ar_app_load(context, KEY_MODE, LIFE_SHARED), LIFE_EACH);
    app->one_life = ar_app_load(context, KEY_ONE_LIFE, 0) != 0;
    app->seats_turned = (int)LV_CLAMP(0, ar_app_load(context, KEY_TURNED, 0), LIFE_PLAYERS_MAX - 1);
    life_seats_load(context);
    life_setup_load(context);
    life_state_t saved = {0};
    size_t size = ar_app_load_data(context, KEY_GAME, &saved, sizeof(saved));
    if (life_state_read(now, &saved, size)) {
        app->paused = life_clock_limited(app);
        if (ar_app_load_data(context, KEY_TIMES, &app->times, sizeof(app->times)) != sizeof(app->times)) {
            memset(&app->times, 0, sizeof(app->times));
            app->times.total = (uint32_t)LV_MAX(ar_app_load(context, KEY_CLOCK, 0), 0);
        }
        life_graph_load(context);
    } else {
        memset(now, 0, sizeof(*now));
    }
    life_open_page(context, now->players > 0 ? PAGE_TABLE : PAGE_MODE);
    return ar_app_every(context, TICK_MS, on_tick) && ar_app_every(context, SPIN_MS, on_spin) &&
           ar_app_every(context, LIFE_ROOM_MS, life_room_work);
}

const ar_app_t app_life = {
    .manifest = {
        .id = "com.arrudeia.life",
        .name = "Vida",
        .version = "0.12.7",
        .icon = AR_ICON_HEART,
        .color = AR_COLOR_RED,
        .permissions = AR_PERMISSION_STORAGE | AR_PERMISSION_ROOM,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(life_app_t),
    .create = life_create,
    .pause = life_pause,
    .knob = life_knob,
};
