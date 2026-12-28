#include "life_app.h"

#include <string.h>

/* What the table agreed on: the clock, the match and the house rules. They
 * stay from one game to the next. */

#define KEY_RULES "rules"
#define SETUP_VERSION 1
#define TURN_LIMIT_MIN 10
#define TURN_LIMIT_MAX 3600
#define TOTAL_LIMIT_MIN 60
#define TOTAL_LIMIT_MAX (3 * 3600)
#define SOON_S 10  /* the last seconds are in another colour */

typedef enum { RULE_CLOCK, RULE_LIMIT, RULE_BEST_OF, RULE_FIRST, RULE_OUT, RULE_COMMANDER, RULE_POISON, RULE_SEPARATE, RULE_ATTACK, RULE_COUNT } rule_t;

static const life_setup_t usual = {
    .version = SETUP_VERSION, .clock = LIFE_CLOCK_FREE, .turn_limit = 120, .total_limit = 25 * 60,
    .rules = {LIFE_COMMANDER_LETHAL, LIFE_POISON_LETHAL, 0, 1},
};

void life_setup_load(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_setup_t setup;

    app->setup = usual;
    if (ar_app_load_data(context, KEY_RULES, &setup, sizeof(setup)) != sizeof(setup) || setup.version != SETUP_VERSION) return;
    if (setup.clock > LIFE_CLOCK_CHESS || setup.in_order > 1 || setup.plain_attack > 1 || !life_rules_valid(&setup.rules)) return;
    if (setup.turn_limit < TURN_LIMIT_MIN || setup.turn_limit > TURN_LIMIT_MAX) return;
    if (setup.total_limit < TOTAL_LIMIT_MIN || setup.total_limit > TOTAL_LIMIT_MAX) return;
    app->setup = setup;
}

/* ---------- the clock ---------- */

bool life_clock_limited(const life_app_t *app)
{
    /* In a room each device counts by itself, so there is no common limit. */
    return app->setup.clock != LIFE_CLOCK_FREE && !life_in_room(app);
}

static uint32_t this_turn(const life_app_t *app)
{
    return (uint32_t)app->game.now.turn << 8 | app->game.now.turn_player;
}

void life_clock_restart(life_app_t *app)
{
    app->clock_turn = this_turn(app);
    app->turn_seconds = 0;
    /* The first second of a turn is a whole one. */
    if (app->setup.clock == LIFE_CLOCK_TURN) app->second_ms = 0;
}

static uint32_t seconds_left(const life_app_t *app)
{
    bool chess = app->setup.clock == LIFE_CLOCK_CHESS;
    uint32_t limit = chess ? app->setup.total_limit : app->setup.turn_limit;
    uint32_t used = chess ? app->times.turn[app->game.now.turn_player] : app->clock_turn == this_turn(app) ? app->turn_seconds : 0;

    return used < limit ? limit - used : 0;
}

void life_clock_second(life_app_t *app)
{
    bool over = life_winner(&app->game.now) != LIFE_NOBODY;

    if (app->paused) return;
    app->times.total++;
    if (life_clock_limited(app) && over) return;
    uint32_t before = seconds_left(app);
    if (app->clock_turn != this_turn(app)) life_clock_restart(app);
    app->turn_seconds++;
    app->times.turn[app->game.now.turn_player]++;
    if (!life_clock_limited(app) || before == 0) return;
    if (seconds_left(app) == 0) ar_app_sound(1500, 600);
    else if (seconds_left(app) == SOON_S) ar_app_sound(1200, 80);
}

uint32_t life_clock_show(const life_app_t *app, char *text, size_t size)
{
    uint32_t left = seconds_left(app);

    life_clock_text(life_clock_limited(app) ? left : app->times.total, text, size);
    if (!life_clock_limited(app) || left > SOON_S) return AR_COLOR_MUTED;
    return left == 0 ? LIFE_LOSS : AR_COLOR_YELLOW;
}

/* ---------- the page ---------- */

/* Longer times go in longer steps. */
static int step_limit(int seconds, int detents, int least, int most)
{
    int way = detents < 0 ? -1 : 1;

    for (int i = 0; i < LV_ABS(detents); i++) {
        int from = way < 0 ? seconds - 1 : seconds;
        int step = from < 120 ? 10 : from < 600 ? 30 : from < 3600 ? 60 : 300;
        seconds = LV_CLAMP(least, seconds + way * step, most);
    }
    return seconds;
}

static void show_rules(life_app_t *app)
{
    static const char *const clocks[] = {"Livre", "Por vez", "Xadrez"};
    const life_setup_t *setup = &app->setup;
    const life_rules_t *rules = &setup->rules;
    char text[RULE_COUNT][12] = {{0}};

    lv_snprintf(text[RULE_CLOCK], sizeof(text[0]), "%s", clocks[setup->clock]);
    if (setup->clock == LIFE_CLOCK_FREE) lv_snprintf(text[RULE_LIMIT], sizeof(text[0]), "Sem limite");
    else life_clock_text(setup->clock == LIFE_CLOCK_CHESS ? setup->total_limit : setup->turn_limit, text[RULE_LIMIT], sizeof(text[0]));
    lv_snprintf(text[RULE_BEST_OF], sizeof(text[0]), rules->best_of == 1 ? "1 jogo" : "%d jogos", rules->best_of);
    lv_snprintf(text[RULE_FIRST], sizeof(text[0]), "%s", setup->in_order ? "Em ordem" : "Sorteio");
    lv_snprintf(text[RULE_OUT], sizeof(text[0]), "%s", rules->options & LIFE_RULE_NOBODY_OUT ? "Não" : "Sim");
    lv_snprintf(text[RULE_COMMANDER], sizeof(text[0]), rules->commander_lethal > 0 ? "%d" : "Nunca", rules->commander_lethal);
    lv_snprintf(text[RULE_POISON], sizeof(text[0]), rules->poison_lethal > 0 ? "%d" : "Nunca", rules->poison_lethal);
    lv_snprintf(text[RULE_SEPARATE], sizeof(text[0]), "%s", rules->options & LIFE_RULE_SEPARATE ? "Não" : "Sim");
    lv_snprintf(text[RULE_ATTACK], sizeof(text[0]), "%s", setup->plain_attack ? "Não" : "Sim");
    for (int i = 0; i < RULE_COUNT; i++) life_set_text(app->row_value[i], text[i]);
}

void life_rules_refresh(life_app_t *app) { show_rules(app); }

static int around(int value, int count) { return (value % count + count) % count; }

static void change_rule(ar_app_context_t *context, rule_t rule, int detents)
{
    life_app_t *app = ar_app_data(context);
    life_setup_t *setup = &app->setup;
    life_rules_t *rules = &setup->rules;

    switch (rule) {
    case RULE_CLOCK:
        setup->clock = (uint8_t)around(setup->clock + detents, LIFE_CLOCK_CHESS + 1);
        app->paused = false;
        life_clock_restart(app);
        break;
    case RULE_LIMIT:
        if (setup->clock == LIFE_CLOCK_TURN) setup->turn_limit = (uint16_t)step_limit(setup->turn_limit, detents, TURN_LIMIT_MIN, TURN_LIMIT_MAX);
        if (setup->clock == LIFE_CLOCK_CHESS) setup->total_limit = (uint16_t)step_limit(setup->total_limit, detents, TOTAL_LIMIT_MIN, TOTAL_LIMIT_MAX);
        break;
    case RULE_BEST_OF: rules->best_of = (uint8_t)(around(rules->best_of / 2 + detents, LIFE_BEST_OF_MAX / 2 + 1) * 2 + 1); break;
    case RULE_FIRST: setup->in_order = (uint8_t)around(setup->in_order + detents, 2); break;
    case RULE_OUT: if (detents % 2 != 0) rules->options ^= LIFE_RULE_NOBODY_OUT; break;
    case RULE_COMMANDER: rules->commander_lethal = (uint8_t)LV_CLAMP(0, rules->commander_lethal + detents, LIFE_COUNT_MAX); break;
    case RULE_POISON: rules->poison_lethal = (uint8_t)LV_CLAMP(0, rules->poison_lethal + detents, LIFE_COUNT_MAX); break;
    case RULE_SEPARATE: if (detents % 2 != 0) rules->options ^= LIFE_RULE_SEPARATE; break;
    case RULE_ATTACK: setup->plain_attack = (uint8_t)around(setup->plain_attack + detents, 2); break;
    case RULE_COUNT: return;
    }
    life_setup_use(context);
    show_rules(app);
}

void life_setup_use(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    ar_app_save_data(context, KEY_RULES, &app->setup, sizeof(app->setup));
    life_use_rules(&app->game, &app->setup.rules);
    if (app->game.now.players > 0) life_save(context);
}

void life_rules_knob(ar_app_context_t *context, int detents)
{
    const life_app_t *app = ar_app_data(context);
    if (app->focus >= 0) change_rule(context, (rule_t)app->focus, detents);
}

/* The first tap chooses the row; the next ones change it. */
static void on_rule(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    int row = life_index_of(event);

    if (app->focus == row) change_rule(context, (rule_t)row, 1);
    else app->focus = ar_ui_list_knob(app->list, app->focus, row - app->focus);
}

static void on_usual(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->setup = usual;
    app->paused = false;
    life_setup_use(context);
    show_rules(app);
}

static void on_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->rules_back);
}

void life_rules_build(ar_app_context_t *context, lv_obj_t *box)
{
    static const char *const names[RULE_COUNT] = {
        [RULE_CLOCK] = "Relógio", [RULE_LIMIT] = "Tempo", [RULE_BEST_OF] = "Melhor de", [RULE_FIRST] = "Quem começa",
        [RULE_OUT] = "Tira do jogo", [RULE_COMMANDER] = "Comandante mata", [RULE_POISON] = "Veneno mata",
        [RULE_SEPARATE] = "Cmd. tira vida", [RULE_ATTACK] = "Ataca com Cmd.",
    };
    life_app_t *app = ar_app_data(context);

    life_start_list(app, box, "Regras");
    for (int i = 0; i < RULE_COUNT; i++) {
        lv_obj_t *row = ar_ui_list_row(app->list, on_rule, context);
        lv_obj_set_user_data(row, (void *)(intptr_t)i);
        lv_obj_align(ar_ui_label(row, names[i], &ar_font_16, AR_COLOR_TEXT), LV_ALIGN_LEFT_MID, 22, 0);
        app->row_value[i] = ar_ui_label(row, "", &ar_font_16, LIFE_GAIN);
        lv_obj_align(app->row_value[i], LV_ALIGN_RIGHT_MID, -22, 0);
    }
    app->focus = ar_ui_list_knob(app->list, -1, 1);
    life_add_bottom(context, box, "Padrão", on_usual, "Pronto", on_done);
}
