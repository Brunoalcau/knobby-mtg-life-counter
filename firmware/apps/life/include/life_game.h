#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Rules of the life counter. No screen and no storage here. */

#define LIFE_PLAYERS_MAX 4
#define LIFE_MIN -99
#define LIFE_MAX 999
#define LIFE_START_MAX 200
#define LIFE_COUNT_MAX 99
#define LIFE_COMMANDER_LETHAL 21  /* from the same commander; the usual rule */
#define LIFE_POISON_LETHAL 10
#define LIFE_BEST_OF_MAX 5
#define LIFE_UNDO_MAX 30

/* Everything the knob can change about a player, or about the table. */
typedef enum {
    LIFE_TOTAL,
    LIFE_COMMANDER,  /* + the opponent, 0 to 3; also takes the same life */
    LIFE_POISON = LIFE_COMMANDER + LIFE_PLAYERS_MAX,
    LIFE_RADIATION,
    LIFE_TAX,        /* of the commander: goes two by two */
    LIFE_PARTNER_TAX,
    LIFE_ENERGY,
    LIFE_EXPERIENCE,
    LIFE_TREASURE,
    LIFE_FOOD,
    LIFE_STORM,
    LIFE_MONARCH,    /* the first of the four that are only yes or no */
    LIFE_INITIATIVE,
    LIFE_BLESSING,
    LIFE_GAVE_UP,
    LIFE_MANA,       /* + the colour, 0 to 5; belongs to the table */
    LIFE_WHAT_COUNT = LIFE_MANA + 6,
} life_what_t;

#define LIFE_COUNTERS (LIFE_MONARCH - LIFE_POISON)
#define LIFE_MANA_COLORS (LIFE_WHAT_COUNT - LIFE_MANA)

typedef enum { LIFE_NO_DAY, LIFE_DAY, LIFE_NIGHT } life_day_t;

/* What a table can agree on. The same for every step of a game. */
typedef struct {
    uint8_t commander_lethal;  /* 0: never */
    uint8_t poison_lethal;     /* 0: never */
    uint8_t options;           /* LIFE_RULE_ */
    uint8_t best_of;           /* 1, 3 or 5 games */
} life_rules_t;
#define LIFE_RULE_NOBODY_OUT (1u << 0)  /* only who gives up is out */
#define LIFE_RULE_SEPARATE   (1u << 1)  /* damage of a commander does not take life */
#define LIFE_USUAL_RULES ((life_rules_t){LIFE_COMMANDER_LETHAL, LIFE_POISON_LETHAL, 0, 1})

/* What is saved, in one piece. Change the version when this changes. It has no
 * names on purpose: a name is personal data and the game does not need it. */
#define LIFE_VERSION 3
typedef struct {
    uint8_t version;
    uint8_t players;  /* 0: no game yet */
    uint8_t start;    /* life at the beginning */
    uint8_t pairs;    /* two players per side of the table, instead of one */
    int16_t life[LIFE_PLAYERS_MAX];
    uint8_t counters[LIFE_PLAYERS_MAX][LIFE_COUNTERS];
    uint8_t commander[LIFE_PLAYERS_MAX][LIFE_PLAYERS_MAX];  /* [who took it][from whom] */
    uint8_t mana[LIFE_MANA_COLORS];
    uint8_t turn_player;
    uint8_t first_player;
    uint16_t turn;       /* rounds of the table, from 1 */
    uint8_t monarch;     /* player + 1, or 0 */
    uint8_t initiative;  /* player + 1, or 0 */
    uint8_t blessing;    /* one bit per player */
    uint8_t gave_up;     /* one bit per player */
    uint8_t day;         /* life_day_t */
    uint8_t reversed;    /* turns go counter-clockwise */
    /* Since version 3. */
    life_rules_t rules;
    uint8_t wins[LIFE_PLAYERS_MAX];  /* games of this match, before this one */
    uint8_t games;       /* played before this one, with the draws */
    uint8_t recorded;  /* this game was already counted: which one, or 0 */
} life_state_t;
#define LIFE_SIZE_V2 80  /* the same without what came later */
static_assert(sizeof(life_state_t) == 90, "no padding: states are compared byte by byte");

typedef struct {
    life_state_t now;
    life_state_t past[LIFE_UNDO_MAX];  /* oldest first */
    int past_count;
} life_game_t;

typedef enum { LIFE_ALIVE, LIFE_OUT_LIFE, LIFE_OUT_COMMANDER, LIFE_OUT_POISON, LIFE_OUT_GAVE_UP } life_outcome_t;

/* False if the bytes are not a game this version can continue. */
bool life_state_valid(const life_state_t *state);
/* Reads what was saved, also by version 2. */
bool life_state_read(life_state_t *state, const void *saved, size_t size);

bool life_rules_valid(const life_rules_t *rules);
/* For the whole game, also for what an undo brings back. */
void life_use_rules(life_game_t *game, const life_rules_t *rules);
/* Games needed to win the match. */
int life_wins_needed(const life_rules_t *rules);
/* Counts this game and starts the next one of the match, or a new match when
 * this win ends it. winner: player + 1, or 0 for a draw. Undone as a new game. */
void life_next_game(life_game_t *game, int winner, int first_player);

/* Marks the beginning of a move: an undo comes back to here. */
void life_begin_move(life_game_t *game);
bool life_can_undo(const life_game_t *game);
/* Takes back everything the last move changed. */
bool life_undo(life_game_t *game);

/* Can be undone too, which brings the old game back. Keeps the seats, the rules
 * and the direction of the turns, and begins a match. */
void life_new_game(life_game_t *game, int players, int start, int first_player);

int life_get(const life_state_t *state, int player, life_what_t what);
/* Every value has limits. Yes or no: positive is yes, negative is no. */
void life_add(life_game_t *game, int player, life_what_t what, int amount);
bool life_is_yes_or_no(life_what_t what);

/* One attack on every player in targets (one bit each). */
#define LIFE_ATTACK_COMMANDER (1u << 0)
#define LIFE_ATTACK_POISON    (1u << 1)  /* poison instead of losing life */
#define LIFE_ATTACK_LIFELINK  (1u << 2)  /* the attacker gains what was dealt */
#define LIFE_ATTACK_DRAIN     (1u << 3)  /* gains it once, however many lose it */
#define LIFE_ATTACK_KINDS     4
/* A negative amount heals, and has no kind. Whoever takes the hit loses the
 * monarchy and the initiative to the attacker, but not when it is a drain. */
void life_attack(life_game_t *game, int from, unsigned targets, int amount, unsigned kind);
/* Who would be out after it, one bit each. */
unsigned life_attack_kills(const life_state_t *state, int from, unsigned targets, int amount, unsigned kind);

/* To the next player still in the game. */
void life_pass_turn(life_game_t *game);

int life_worst_commander(const life_state_t *state, int player);
/* Follows the numbers: correcting one can bring a player back. */
life_outcome_t life_outcome(const life_state_t *state, int player);

/* The only one still in a game of two or more, or -1. */
int life_winner(const life_state_t *state);

/* Full name of a value, in Portuguese. */
const char *life_name(life_what_t what);
/* What a player has, the most dangerous first. Writes at most `most` (1 or more) and returns how many there are. */
int life_marks(const life_state_t *state, int player, life_what_t *marks, int most);
/* Short enough for the centre of the table: "12:34", then "1h02". */
void life_clock_text(uint32_t seconds, char *text, size_t size);
/* What changed between two states, for the history. */
void life_describe(const life_state_t *before, const life_state_t *after, const char *const names[LIFE_PLAYERS_MAX],
                   char *text, size_t size);
