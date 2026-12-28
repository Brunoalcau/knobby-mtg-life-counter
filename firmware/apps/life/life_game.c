#include "life_game.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int limit(int value, int minimum, int maximum)
{
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

static bool all_within(const uint8_t *values, size_t count, int maximum)
{
    for (size_t i = 0; i < count; i++) {
        if (values[i] > maximum) return false;
    }
    return true;
}

bool life_rules_valid(const life_rules_t *rules)
{
    return rules->commander_lethal <= LIFE_COUNT_MAX && rules->poison_lethal <= LIFE_COUNT_MAX &&
           (rules->options & ~(LIFE_RULE_NOBODY_OUT | LIFE_RULE_SEPARATE)) == 0 &&
           rules->best_of <= LIFE_BEST_OF_MAX && rules->best_of % 2 == 1;
}

bool life_state_read(life_state_t *state, const void *saved, size_t size)
{
    life_state_t read;

    memset(&read, 0, sizeof(read));
    if (size == sizeof(read)) {
        memcpy(&read, saved, size);
    } else if (size == LIFE_SIZE_V2 && ((const uint8_t *)saved)[0] == 2) {
        memcpy(&read, saved, size);
        read.version = LIFE_VERSION;
        read.rules = LIFE_USUAL_RULES;
    }
    if (!life_state_valid(&read)) return false;
    *state = read;
    return true;
}

bool life_state_valid(const life_state_t *state)
{
    if (state->version != LIFE_VERSION || state->players < 1 || state->players > LIFE_PLAYERS_MAX) return false;
    if (state->start == 0 || state->start > LIFE_START_MAX || state->turn == 0) return false;
    if (state->turn_player >= state->players || state->first_player >= state->players) return false;
    if (state->monarch > state->players || state->initiative > state->players) return false;
    if (state->day > LIFE_NIGHT || state->pairs > 1 || state->reversed > 1) return false;
    if (!life_rules_valid(&state->rules)) return false;
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (state->life[i] < LIFE_MIN || state->life[i] > LIFE_MAX) return false;
    }
    return all_within(&state->counters[0][0], sizeof(state->counters), LIFE_COUNT_MAX) &&
           all_within(&state->commander[0][0], sizeof(state->commander), LIFE_COUNT_MAX) &&
           all_within(state->mana, sizeof(state->mana), LIFE_COUNT_MAX) &&
           all_within(state->wins, sizeof(state->wins), LIFE_BEST_OF_MAX);
}

/* ---------- undo ---------- */

static bool same_as_now(const life_game_t *game, const life_state_t *state)
{
    return memcmp(&game->now, state, sizeof(*state)) == 0;
}

void life_begin_move(life_game_t *game)
{
    if (game->now.players == 0) return;
    /* A move that changed nothing is not worth an undo. */
    if (game->past_count > 0 && same_as_now(game, &game->past[game->past_count - 1])) return;
    if (game->past_count == LIFE_UNDO_MAX) {
        memmove(&game->past[0], &game->past[1], sizeof(game->past) - sizeof(game->past[0]));
        game->past_count--;
    }
    game->past[game->past_count++] = game->now;
}

bool life_can_undo(const life_game_t *game)
{
    for (int i = 0; i < game->past_count; i++) {
        if (!same_as_now(game, &game->past[i])) return true;
    }
    return false;
}

bool life_undo(life_game_t *game)
{
    while (game->past_count > 0) {
        const life_state_t *last = &game->past[--game->past_count];
        if (same_as_now(game, last)) continue;
        game->now = *last;
        return true;
    }
    return false;
}

void life_new_game(life_game_t *game, int players, int start, int first_player)
{
    life_state_t *now = &game->now;
    uint8_t pairs = now->pairs;
    uint8_t reversed = now->reversed;
    life_rules_t rules = now->players > 0 ? now->rules : LIFE_USUAL_RULES;

    life_begin_move(game);
    memset(now, 0, sizeof(*now));
    now->version = LIFE_VERSION;
    now->players = (uint8_t)limit(players, 1, LIFE_PLAYERS_MAX);
    now->start = (uint8_t)limit(start, 1, LIFE_START_MAX);
    now->pairs = pairs;
    now->reversed = reversed;
    now->rules = rules;
    now->first_player = now->turn_player = (uint8_t)limit(first_player, 0, now->players - 1);
    now->turn = 1;
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) now->life[i] = now->start;
}

void life_use_rules(life_game_t *game, const life_rules_t *rules)
{
    if (game->now.players > 0) game->now.rules = *rules;
    for (int i = 0; i < game->past_count; i++) game->past[i].rules = *rules;
}

int life_wins_needed(const life_rules_t *rules)
{
    return rules->best_of / 2 + 1;
}

void life_next_game(life_game_t *game, int winner, int first_player)
{
    life_state_t *now = &game->now;
    uint8_t wins[LIFE_PLAYERS_MAX];
    int games = limit(now->games + 1, 0, UINT8_MAX);

    memcpy(wins, now->wins, sizeof(wins));
    bool ends = winner > 0 && ++wins[winner - 1] >= life_wins_needed(&now->rules);
    life_new_game(game, now->players, now->start, first_player);
    if (ends) return;
    memcpy(now->wins, wins, sizeof(wins));
    now->games = (uint8_t)games;
}

/* ---------- values ---------- */

bool life_is_yes_or_no(life_what_t what)
{
    return what >= LIFE_MONARCH && what <= LIFE_GAVE_UP;
}

int life_get(const life_state_t *state, int player, life_what_t what)
{
    if (what == LIFE_TOTAL) return state->life[player];
    if (what < LIFE_POISON) return state->commander[player][what - LIFE_COMMANDER];
    if (what < LIFE_MONARCH) return state->counters[player][what - LIFE_POISON];
    if (what == LIFE_MONARCH) return state->monarch == player + 1;
    if (what == LIFE_INITIATIVE) return state->initiative == player + 1;
    if (what == LIFE_BLESSING) return state->blessing >> player & 1;
    if (what == LIFE_GAVE_UP) return state->gave_up >> player & 1;
    return state->mana[what - LIFE_MANA];
}

static int add_count(uint8_t *count, int amount)
{
    int before = *count;

    *count = (uint8_t)limit(before + amount, 0, LIFE_COUNT_MAX);
    return *count - before;
}

static void add_life(life_state_t *state, int player, int amount)
{
    state->life[player] = (int16_t)limit(state->life[player] + amount, LIFE_MIN, LIFE_MAX);
}

/* Only one player at a time can hold these. */
static void hold(uint8_t *holder, int player, bool yes)
{
    if (yes) *holder = (uint8_t)(player + 1);
    else if (*holder == player + 1) *holder = 0;
}

static void set_bit(uint8_t *bits, int player, bool yes)
{
    *bits = (uint8_t)(yes ? *bits | 1u << player : *bits & ~(1u << player));
}

void life_add(life_game_t *game, int player, life_what_t what, int amount)
{
    life_state_t *now = &game->now;

    if (amount == 0) return;
    if (what == LIFE_TOTAL) {
        add_life(now, player, amount);
    } else if (what < LIFE_POISON) {
        /* What was not counted must not change the life. */
        int counted = add_count(&now->commander[player][what - LIFE_COMMANDER], amount);
        if ((now->rules.options & LIFE_RULE_SEPARATE) == 0) add_life(now, player, -counted);
    } else if (what < LIFE_MONARCH) {
        uint8_t *count = &now->counters[player][what - LIFE_POISON];
        bool tax = what == LIFE_TAX || what == LIFE_PARTNER_TAX;
        if (!tax) add_count(count, amount);
        else *count = (uint8_t)limit(*count + amount * 2, 0, LIFE_COUNT_MAX - 1);
    } else if (what == LIFE_MONARCH) {
        hold(&now->monarch, player, amount > 0);
    } else if (what == LIFE_INITIATIVE) {
        hold(&now->initiative, player, amount > 0);
    } else if (what == LIFE_BLESSING) {
        set_bit(&now->blessing, player, amount > 0);
    } else if (what == LIFE_GAVE_UP) {
        set_bit(&now->gave_up, player, amount > 0);
    } else {
        add_count(&now->mana[what - LIFE_MANA], amount);
    }
}

static void attack(life_state_t *now, int from, unsigned targets, int amount, unsigned kind)
{
    bool apart = (kind & LIFE_ATTACK_COMMANDER) && (now->rules.options & LIFE_RULE_SEPARATE);
    int hits = 0;

    for (int player = 0; player < now->players; player++) {
        if (player == from || (targets >> player & 1) == 0) continue;
        hits++;
        if (kind & LIFE_ATTACK_POISON) add_count(&now->counters[player][0], amount);
        else if (!apart) add_life(now, player, -amount);
        if (kind & LIFE_ATTACK_COMMANDER) add_count(&now->commander[player][from], amount);
        if (amount < 0 || (kind & LIFE_ATTACK_DRAIN)) continue;
        if (now->monarch == player + 1) now->monarch = (uint8_t)(from + 1);
        if (now->initiative == player + 1) now->initiative = (uint8_t)(from + 1);
    }
    if (kind & LIFE_ATTACK_DRAIN) add_life(now, from, hits > 0 ? amount : 0);
    else if (kind & LIFE_ATTACK_LIFELINK) add_life(now, from, amount * hits);
}

void life_attack(life_game_t *game, int from, unsigned targets, int amount, unsigned kind)
{
    attack(&game->now, from, targets, amount, kind);
}

unsigned life_attack_kills(const life_state_t *state, int from, unsigned targets, int amount, unsigned kind)
{
    life_state_t after = *state;
    unsigned kills = 0;

    attack(&after, from, targets, amount, kind);
    for (int player = 0; player < after.players; player++) {
        if (life_outcome(state, player) == LIFE_ALIVE && life_outcome(&after, player) != LIFE_ALIVE) kills |= 1u << player;
    }
    return kills;
}

void life_pass_turn(life_game_t *game)
{
    life_state_t *now = &game->now;
    int step = now->reversed ? now->players - 1 : 1;
    int player = now->turn_player;

    for (int i = 0; i < now->players; i++) {
        player = (player + step) % now->players;
        /* The round ends where it began, even if that player is out. */
        if (player == now->first_player && now->turn < UINT16_MAX) now->turn++;
        if (life_outcome(now, player) == LIFE_ALIVE) break;
    }
    now->turn_player = (uint8_t)player;
}

int life_worst_commander(const life_state_t *state, int player)
{
    int worst = 0;

    for (int from = 0; from < LIFE_PLAYERS_MAX; from++) {
        if (state->commander[player][from] > worst) worst = state->commander[player][from];
    }
    return worst;
}

life_outcome_t life_outcome(const life_state_t *state, int player)
{
    if (state->gave_up >> player & 1) return LIFE_OUT_GAVE_UP;
    const life_rules_t *rules = &state->rules;
    if (rules->options & LIFE_RULE_NOBODY_OUT) return LIFE_ALIVE;
    if (state->life[player] <= 0) return LIFE_OUT_LIFE;
    if (rules->commander_lethal > 0 && life_worst_commander(state, player) >= rules->commander_lethal) return LIFE_OUT_COMMANDER;
    if (rules->poison_lethal > 0 && life_get(state, player, LIFE_POISON) >= rules->poison_lethal) return LIFE_OUT_POISON;
    return LIFE_ALIVE;
}

int life_winner(const life_state_t *state)
{
    int winner = -1;

    if (state->players < 2) return -1;
    for (int player = 0; player < state->players; player++) {
        if (life_outcome(state, player) != LIFE_ALIVE) continue;
        if (winner >= 0) return -1;
        winner = player;
    }
    return winner;
}

/* ---------- words ---------- */

static const struct { const char *name; const char *brief; } words[LIFE_WHAT_COUNT] = {
    [LIFE_TOTAL] = {"Vida", ""},
    [LIFE_COMMANDER] = {"Comandante 1", "Cmd"},
    [LIFE_COMMANDER + 1] = {"Comandante 2", "Cmd"},
    [LIFE_COMMANDER + 2] = {"Comandante 3", "Cmd"},
    [LIFE_COMMANDER + 3] = {"Comandante 4", "Cmd"},
    [LIFE_POISON] = {"Veneno", "Ven"},
    [LIFE_RADIATION] = {"Radiação", "Rad"},
    [LIFE_TAX] = {"Taxa", "Taxa"},
    [LIFE_PARTNER_TAX] = {"Taxa do parceiro", "Parc"},
    [LIFE_ENERGY] = {"Energia", "Ener"},
    [LIFE_EXPERIENCE] = {"Experiência", "Exp"},
    [LIFE_TREASURE] = {"Tesouro", "Tes"},
    [LIFE_FOOD] = {"Comida", "Com"},
    [LIFE_STORM] = {"Tempestade", "Temp"},
    [LIFE_MONARCH] = {"Monarca", "Monarca"},
    [LIFE_INITIATIVE] = {"Iniciativa", "Iniciat."},
    [LIFE_BLESSING] = {"Bênção", "Bênção"},
    [LIFE_GAVE_UP] = {"Desistiu", ""},
    [LIFE_MANA] = {"Branco", ""},
    [LIFE_MANA + 1] = {"Azul", ""},
    [LIFE_MANA + 2] = {"Preto", ""},
    [LIFE_MANA + 3] = {"Vermelho", ""},
    [LIFE_MANA + 4] = {"Verde", ""},
    [LIFE_MANA + 5] = {"Incolor", ""},
};

const char *life_name(life_what_t what)
{
    return words[what].name;
}

__attribute__((format(printf, 3, 4)))
static void append(char *text, size_t size, const char *format, ...)
{
    size_t used = strlen(text);
    va_list values;

    va_start(values, format);
    vsnprintf(text + used, size - used, format, values);
    va_end(values);
}

int life_marks(const life_state_t *state, int player, life_what_t *marks, int most)
{
    /* What can end the game first. */
    static const uint8_t order[] = {LIFE_POISON, LIFE_MONARCH, LIFE_INITIATIVE,
                                    LIFE_COMMANDER, LIFE_COMMANDER + 1, LIFE_COMMANDER + 2, LIFE_COMMANDER + 3,
                                    LIFE_RADIATION, LIFE_TAX, LIFE_PARTNER_TAX, LIFE_ENERGY, LIFE_EXPERIENCE,
                                    LIFE_TREASURE, LIFE_FOOD, LIFE_STORM, LIFE_BLESSING};
    int worst = 0;
    int count = 0;

    for (int from = 1; from < LIFE_PLAYERS_MAX; from++) {
        if (state->commander[player][from] > state->commander[player][worst]) worst = from;
    }
    if (state->commander[player][worst] > 0) marks[count++] = (life_what_t)(LIFE_COMMANDER + worst);
    for (size_t i = 0; i < sizeof(order); i++) {
        if (order[i] == LIFE_COMMANDER + worst || life_get(state, player, (life_what_t)order[i]) == 0) continue;
        if (count < most) marks[count] = (life_what_t)order[i];
        count++;
    }
    return count;
}

void life_clock_text(uint32_t seconds, char *text, size_t size)
{
    int minutes = (int)(seconds / 60);

    if (minutes < 60) snprintf(text, size, "%d:%02d", minutes, (int)(seconds % 60));
    else snprintf(text, size, "%dh%02d", minutes / 60, minutes % 60);
}

void life_describe(const life_state_t *before, const life_state_t *after, const char *const names[LIFE_PLAYERS_MAX],
                   char *text, size_t size)
{
    static const char *const days[] = {"Sem dia ou noite", "Dia", "Noite"};
    const char *between = "";

    text[0] = '\0';
    if (after->turn < before->turn || after->players != before->players || after->start != before->start) {
        append(text, size, "Nova partida");
        return;
    }
    for (int player = 0; player < after->players; player++) {
        for (int what = LIFE_TOTAL; what < LIFE_MANA; what++) {
            int old = life_get(before, player, (life_what_t)what);
            int now = life_get(after, player, (life_what_t)what);
            if (old == now) continue;
            append(text, size, "%s%s ", between, names[player]);
            between = ", ";
            if (what == LIFE_TOTAL) append(text, size, "%+d", now - old);
            else if (!life_is_yes_or_no((life_what_t)what)) append(text, size, "%s %+d", words[what].brief, now - old);
            else append(text, size, "%s%s", now ? "" : "sem ", words[what].name);
        }
    }
    for (int what = LIFE_MANA; what < LIFE_WHAT_COUNT; what++) {
        int change = life_get(after, 0, (life_what_t)what) - life_get(before, 0, (life_what_t)what);
        if (change == 0) continue;
        append(text, size, "%s%s %+d", between, words[what].name, change);
        between = ", ";
    }
    if (after->day != before->day) {
        append(text, size, "%s%s", between, days[after->day]);
        between = ", ";
    }
    if (after->turn_player != before->turn_player || after->turn != before->turn) {
        append(text, size, "%sVez: %s", between, names[after->turn_player]);
    }
    if (text[0] == '\0') append(text, size, "Mesa ajustada");
}
