#include "life_app.h"

#include <string.h>

/* The end of a game: who won, and the last games. */

#define KEY_PAST "past%d"
#define WIN_WAIT_MS 5000  /* time to take back a mistake before the page opens */

/* Kept only in this device, with the names as they were. The oldest one gives
 * its place to a new one, and the person can erase all of them. */
#define RECORD_VERSION 1
#define RECORDS_MAX 10
typedef struct {
    uint32_t number;  /* grows with each game; 0: nothing here */
    uint32_t seconds;
    uint16_t turn;
    uint8_t version;
    uint8_t players;
    uint8_t winner;   /* player + 1, or 0 for a draw */
    uint8_t color[LIFE_PLAYERS_MAX];
    char name[LIFE_PLAYERS_MAX][LIFE_NAME_MAX + 1];
    uint8_t unused[3];
} record_t;
_Static_assert(sizeof(record_t) == 56 && sizeof(record_t) <= AR_APP_DATA_MAX, "one game in one key");

/* ---------- storage ---------- */

static void record_key(int place, char key[8])
{
    lv_snprintf(key, 8, KEY_PAST, place);
}

static bool load_record(ar_app_context_t *context, int place, record_t *record)
{
    char key[8];

    record_key(place, key);
    if (ar_app_load_data(context, key, record, sizeof(*record)) != sizeof(*record)) return false;
    if (record->version != RECORD_VERSION || record->number == 0) return false;
    if (record->players < 2 || record->players > LIFE_PLAYERS_MAX || record->winner > record->players) return false;
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (record->color[i] >= LIFE_COLOR_COUNT || !life_text_valid(record->name[i], sizeof(record->name[i]))) return false;
    }
    return true;
}

void life_record(ar_app_context_t *context, int winner)
{
    life_app_t *app = ar_app_data(context);
    life_state_t *now = &app->game.now;
    record_t record = {
        .number = 1, .seconds = app->times.total, .turn = now->turn, .version = RECORD_VERSION,
        .players = now->players, .winner = (uint8_t)winner,
    };
    record_t old;
    uint32_t oldest = UINT32_MAX;
    int place = 0;
    char key[8];

    if (now->players < 2 || life_in_room(app)) return;
    if (now->recorded != 0) {
        /* The game after this one was undone: only who won may have changed. */
        if (now->recorded != app->counted.id) return;
        place = app->counted.place;
        record.number = app->counted.number;
        app->people = app->counted.people;
        memcpy(app->deck_tally, app->counted.deck_tally, sizeof(app->deck_tally));
    } else {
        for (int i = 0; i < RECORDS_MAX; i++) {
            uint32_t number = load_record(context, i, &old) ? old.number : 0;
            if (number >= record.number) record.number = number + 1;
            if (number < oldest) {
                oldest = number;
                place = i;
            }
        }
        app->counted.place = place;
        app->counted.number = record.number;
        app->counted.people = app->people;
        memcpy(app->counted.deck_tally, app->deck_tally, sizeof(app->deck_tally));
    }
    life_people_count(context, winner);
    now->recorded = app->counted.id = (uint8_t)(record.number % UINT8_MAX + 1);
    memcpy(record.color, app->seats.color, sizeof(record.color));
    for (int i = 0; i < now->players; i++) memcpy(record.name[i], app->seats.name[i], sizeof(record.name[i]));
    record_key(place, key);
    ar_app_save_data(context, key, &record, sizeof(record));
}

void life_records_forget(ar_app_context_t *context, const char *name)
{
    record_t record;
    char key[8];

    for (int i = 0; i < RECORDS_MAX; i++) {
        bool found = false;
        if (!load_record(context, i, &record)) continue;
        for (int player = 0; player < LIFE_PLAYERS_MAX; player++) {
            if (strcmp(record.name[player], name) != 0) continue;
            memset(record.name[player], 0, sizeof(record.name[player]));
            found = true;
        }
        record_key(i, key);
        if (found) ar_app_save_data(context, key, &record, sizeof(record));
    }
}

/* ---------- who won ---------- */

void life_end_work(ar_app_context_t *context, int passed_ms)
{
    life_app_t *app = ar_app_data(context);
    int winner = life_in_room(app) ? LIFE_NOBODY : life_winner(&app->game.now);
    lv_indev_t *indev = lv_indev_get_next(NULL);
    bool touched = false;

    for (; indev != NULL; indev = lv_indev_get_next(indev)) touched |= lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED;
    if (winner == LIFE_NOBODY) app->told_winner = LIFE_NOBODY;
    bool waits = winner != LIFE_NOBODY && winner != app->told_winner && app->move_left_ms == 0 && !touched &&
                 (app->page == PAGE_TABLE || app->page == PAGE_MINE);
    if (!waits) {
        app->win_left_ms = WIN_WAIT_MS - LIFE_MOVE_MS;
        return;
    }
    if ((app->win_left_ms -= passed_ms) > 0) return;
    app->over_winner = winner + 1;
    app->menu_player = winner;
    ar_app_sound(1200, 120);
    life_open_page(context, PAGE_OVER);
}

void life_over_refresh(life_app_t *app)
{
    int winner = app->over_winner - 1;

    life_set_text(app->life, winner >= 0 ? life_seat_long(app, winner) : "Empate");
    lv_color_t color = winner >= 0 ? life_text_color(app, winner) : lv_color_hex(AR_COLOR_TEXT);
    lv_obj_set_style_text_color(app->life, color, 0);
    lv_obj_set_style_arc_color(app->arc, color, LV_PART_INDICATOR);
    const life_state_t *now = &app->game.now;
    bool match = now->rules.best_of > 1;
    int needed = life_wins_needed(&now->rules);
    bool ends = match && winner >= 0 && now->wins[winner] + 1 >= needed;

    life_set_text(app->note, winner < 0 ? "ninguém venceu" : ends ? "venceu a série" : "venceu a partida");
    life_set_text(app->undo, ends ? AR_ICON_CROWN : AR_ICON_TROPHY);
    if (!match) return;
    life_set_text(app->row_value[0], ends ? "De novo" : "Próxima");
    /* One dot per win that ends the match; this one counts already. */
    for (int player = 0; player < now->players; player++) {
        for (int i = 0; i < needed; i++) {
            lv_obj_t *dot = lv_obj_get_child(app->list, player * needed + i);
            bool won = i < now->wins[player] + (player == winner);
            lv_obj_set_style_bg_opa(dot, won ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        }
    }
}

#define DOT_STEP 17
#define DOT_BETWEEN 12  /* more, between players */

static void add_dots(life_app_t *app, lv_obj_t *box)
{
    const life_state_t *now = &app->game.now;
    int needed = life_wins_needed(&now->rules);
    int one = needed * DOT_STEP + DOT_BETWEEN;

    app->list = ar_ui_box(box, now->players * one, 14);
    lv_obj_align(app->list, LV_ALIGN_CENTER, 0, 82);
    for (int player = 0; player < now->players; player++) {
        for (int i = 0; i < needed; i++) {
            lv_obj_t *dot = ar_ui_circle(app->list, 12, 0);
            lv_obj_set_style_bg_color(dot, life_text_color(app, player), 0);
            lv_obj_set_style_border_color(dot, life_text_color(app, player), 0);
            lv_obj_set_style_border_width(dot, 2, 0);
            lv_obj_align(dot, LV_ALIGN_LEFT_MID, player * one + DOT_BETWEEN / 2 + i * DOT_STEP + (DOT_STEP - 12) / 2, 0);
        }
    }
}

void life_over_knob(life_app_t *app, int detents)
{
    int results = app->game.now.players + 1;

    app->over_winner = ((app->over_winner + detents) % results + results) % results;
    life_over_refresh(app);
}

void life_over_build(ar_app_context_t *context, lv_obj_t *box, lv_event_cb_t on_back, lv_event_cb_t on_again)
{
    life_app_t *app = ar_app_data(context);
    char clock[12];

    /* Whoever closes this page wants to go on with this game. */
    app->told_winner = life_winner(&app->game.now);
    app->arc = ar_ui_edge_arc(box, 0, 1, 0);
    lv_arc_set_value(app->arc, 1);
    app->undo = ar_ui_label(box, AR_ICON_TROPHY, &ar_icons_36, AR_COLOR_YELLOW);
    lv_obj_align(app->undo, LV_ALIGN_CENTER, 0, -100);
    app->life = ar_ui_label(box, "", &ar_font_32, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, -48);
    app->note = ar_ui_label(box, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(app->note, LV_ALIGN_CENTER, 0, -12);
    life_clock_text(app->times.total, clock, sizeof(clock));
    app->title = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
    if (app->game.now.rules.best_of > 1) lv_label_set_text_fmt(app->title, "Jogo %d • melhor de %d • %s", app->game.now.games + 1, app->game.now.rules.best_of, clock);
    else lv_label_set_text_fmt(app->title, "Vez %d • %s", app->game.now.turn, clock);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, 26);
    lv_obj_align(ar_ui_label(box, "Gire para mudar o vencedor", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 58);
    if (app->game.now.rules.best_of > 1) add_dots(app, box);
    life_add_bottom(context, box, "Voltar", on_back, "De novo", on_again);
    lv_obj_t *again = lv_obj_get_child(box, -1), *back = lv_obj_get_child(box, -2);
    app->row_value[0] = lv_obj_get_child(again, 0);
    /* The graph goes between them. */
    lv_obj_set_width(back, 88);
    lv_obj_set_width(again, 88);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, -72, -34);
    lv_obj_align(again, LV_ALIGN_BOTTOM_MID, 72, -34);
    lv_obj_align(ar_ui_icon_button(box, AR_ICON_CHART, life_open_graph, context), LV_ALIGN_BOTTOM_MID, 0, -34);
}

/* ---------- the last games ---------- */

static void on_stats(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_STATS); }

static void on_erase(lv_event_t *event)
{
    static const record_t nothing;
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (!app->erase_armed) {
        app->erase_armed = true;
        lv_label_set_text(lv_obj_get_child(lv_event_get_current_target(event), 0), "Apagar?");
        return;
    }
    for (int i = 0; i < RECORDS_MAX; i++) {
        record_t record;
        char key[8];
        if (!load_record(context, i, &record)) continue;
        record_key(i, key);
        ar_app_save_data(context, key, &nothing, sizeof(nothing));
    }
    app->counted.id = 0;
    life_open_page(context, PAGE_PAST);
}

static void add_record(life_app_t *app, const record_t *record)
{
    lv_obj_t *row = ar_ui_list_row(app->list, NULL, NULL);
    lv_obj_t *who = ar_ui_label(row, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_t *how = ar_ui_label(row, "", &ar_font_16, AR_COLOR_MUTED);
    char clock[12];
    int winner = record->winner - 1;

    lv_obj_set_height(row, 58);
    if (winner < 0) {
        lv_label_set_text(who, "Empate");
    } else {
        if (record->name[winner][0] != '\0') lv_label_set_text_fmt(who, "%s venceu", record->name[winner]);
        else lv_label_set_text_fmt(who, "Jogador %d venceu", winner + 1);
        lv_obj_set_style_text_color(who, lv_color_mix(lv_color_hex(life_palette[record->color[winner]]), lv_color_white(), LV_OPA_60), 0);
    }
    lv_obj_align(who, LV_ALIGN_TOP_MID, 0, 9);
    life_clock_text(record->seconds, clock, sizeof(clock));
    lv_label_set_text_fmt(how, "%d jogadores • vez %d • %s", record->players, record->turn, clock);
    lv_obj_align(how, LV_ALIGN_BOTTOM_MID, 0, -8);
}

void life_past_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    record_t record;
    uint32_t below = UINT32_MAX;
    int shown = 0;

    app->erase_armed = false;
    life_start_list(app, box, "Partidas");
    /* The newest first; only one is in memory at a time. */
    for (;;) {
        uint32_t next = 0;
        int place = 0;
        for (int i = 0; i < RECORDS_MAX; i++) {
            if (!load_record(context, i, &record) || record.number >= below || record.number <= next) continue;
            next = record.number;
            place = i;
        }
        if (next == 0 || !load_record(context, place, &record)) break;
        add_record(app, &record);
        below = next;
        shown++;
    }
    if (shown > 0) {
        life_add_bottom(context, box, "Apagar", on_erase, "Pronto", on_stats);
        return;
    }
    lv_obj_center(ar_ui_label(box, "Nenhuma partida ainda", &ar_font_16, AR_COLOR_MUTED));
    life_add_done(context, box, "Pronto", on_stats);
}

/* ---------- a life typed in ---------- */

#define KEY_ERASE 10

static void on_digit(lv_event_t *event)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    int key = life_index_of(event);

    if (key == KEY_ERASE) app->exact = app->exact >= 10 ? app->exact / 10 : LIFE_NOT_TYPED;
    else if (app->exact == LIFE_NOT_TYPED) app->exact = key;
    else if (app->exact * 10 + key <= LIFE_MAX) app->exact = app->exact * 10 + key;
    life_refresh(app);
}

static void on_leave_exact(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_PLAYER); }

static void on_use_exact(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);

    if (app->exact != LIFE_NOT_TYPED) life_set_exact(context, app->player, app->exact);
    life_open_page(context, PAGE_PLAYER);
}

void life_exact_refresh(life_app_t *app)
{
    int life = app->game.now.life[app->player];
    bool typed = app->exact != LIFE_NOT_TYPED;
    char text[32];

    if (typed) lv_snprintf(text, sizeof(text), "%d", app->exact);
    else lv_snprintf(text, sizeof(text), "Vida: %d", life);
    life_show_words(app->title, text, typed ? &ar_font_32 : &ar_font_22);
    lv_obj_set_style_text_color(app->title, typed ? lv_color_hex(AR_COLOR_TEXT) : life_text_color(app, app->player), 0);
}

void life_exact_knob(life_app_t *app, int detents)
{
    int from = app->exact != LIFE_NOT_TYPED ? app->exact : app->game.now.life[app->player];

    app->exact = LV_CLAMP(0, from + detents, LIFE_MAX);
    life_exact_refresh(app);
}

void life_exact_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);

    app->exact = LIFE_NOT_TYPED;
    app->title = ar_ui_label(box, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, -124);
    life_add_digits(context, box, on_digit);
    life_add_bottom(context, box, "Voltar", on_leave_exact, "Pronto", on_use_exact);
}
