#pragma once

#include "app_life.h"
#include "ar_dice.h"
#include "life_game.h"

/* Shared by the files of this app. */

#define LIFE_DISPLAY_SIZE 360
#define LIFE_MOVE_MS 2500  /* a pause this long ends a move */
#define LIFE_BEGINS_MS 5000  /* to choose someone else to begin */
#define LIFE_NOBODY -1
#define LIFE_TILES_MAX 5   /* at the edge of each player: the counters and how many more */

/* One person, everyone around this device, or one device for each. */
enum { LIFE_SOLO, LIFE_SHARED, LIFE_EACH };

typedef enum {
    PAGE_TABLE, PAGE_PLAYER, PAGE_COUNTERS, PAGE_MARKS, PAGE_SEAT, PAGE_TEXT, PAGE_DECKS, PAGE_DECK, PAGE_ATTACK,
    PAGE_MANA, PAGE_MENU, PAGE_HISTORY, PAGE_STATS, PAGE_MODE, PAGE_NEW, PAGE_SEATING, PAGE_LEAVE, PAGE_DICE,
    PAGE_OVER, PAGE_PAST, PAGE_EXACT, PAGE_RULES, PAGE_ADJUST, PAGE_PEOPLE, PAGE_PERSON, PAGE_SCORES, PAGE_GRAPH,
    PAGE_ROOM, PAGE_ROOM_CODE, PAGE_MINE,  /* one device for each player */
} life_page_t;

#define LIFE_ROWS_MAX 18

/* How each seat looks. It stays from one game to the next. A name is personal
 * data: it is optional, stays in this device, and is never logged or sent. */
#define LIFE_SEATS_VERSION 1
#define LIFE_NAME_MAX 8
#define LIFE_COLOR_COUNT 18
typedef struct {
    uint8_t version;
    uint8_t color[LIFE_PLAYERS_MAX];  /* in the palette; never the same for two */
    char name[LIFE_PLAYERS_MAX][LIFE_NAME_MAX + 1];  /* A to Z and space; "" for none */
} life_seats_t;

/* A deck, kept to be chosen again. Free while version is 0. */
#define LIFE_DECK_VERSION 1
#define LIFE_DECKS_MAX 8
#define LIFE_DECK_NAME_MAX 14
#define LIFE_COMMANDER_NAME_MAX 20
typedef struct {
    uint8_t version;
    char name[LIFE_DECK_NAME_MAX + 1];
    char commander[LIFE_COMMANDER_NAME_MAX + 1];
    char partner[LIFE_COMMANDER_NAME_MAX + 1];
} life_deck_t;

/* Someone who plays often. Free while there is no name, which is under the
 * same rule as the ones of the seats. */
#define LIFE_PEOPLE_MAX 12
typedef struct {
    uint16_t games;
    uint16_t wins;
    uint8_t streak;       /* wins in a row until now */
    uint8_t best_streak;
    uint8_t color;
    uint8_t deck;         /* the last one + 1, or 0 */
    char name[LIFE_NAME_MAX + 1];
    uint8_t unused;
} life_person_t;
typedef struct {
    uint8_t version;
    uint8_t unused;
    life_person_t one[LIFE_PEOPLE_MAX];
} life_people_t;
typedef struct {
    uint16_t games;
    uint16_t wins;
} life_tally_t;

/* The life of everyone, every step seconds. */
#define LIFE_GRAPH_MAX 60
typedef struct {
    uint8_t version;
    uint8_t count;
    uint16_t step;
    uint32_t from;  /* seconds of the game at the first point */
    uint8_t life[LIFE_GRAPH_MAX][LIFE_PLAYERS_MAX];
} life_graph_t;

/* Seconds of this game while the app is open. */
typedef struct {
    uint32_t total;
    uint32_t turn[LIFE_PLAYERS_MAX];  /* in the turns of each player */
} life_times_t;

/* What stays agreed from one game to the next. */
enum { LIFE_CLOCK_FREE, LIFE_CLOCK_TURN, LIFE_CLOCK_CHESS };  /* no limit, one per turn, one per player */
typedef struct {
    uint8_t version;
    uint8_t clock;
    uint16_t turn_limit;   /* seconds */
    uint16_t total_limit;  /* seconds */
    uint8_t in_order;      /* who begins the next game: 1 for the loser, or the next player */
    uint8_t plain_attack;  /* 1: an attack does not begin as damage of a commander */
    life_rules_t rules;
} life_setup_t;

/* A game with one device for each player. */
#define LIFE_ROOM_MS 50
#define LIFE_ROOM_START 40
typedef enum { LIFE_NO_ROOM, LIFE_ROOM_HOST, LIFE_ROOM_GUEST } life_role_t;
typedef struct {
    life_role_t role;
    ar_app_room_t link;
    int seat;            /* of this device */
    bool playing;
    uint8_t present;     /* one bit per seat */
    uint8_t number;      /* of this game in the room */
    int quiet_ms;        /* since the last message out (host) or in (guest) */

    /* Host. */
    bool changed;        /* the others do not know yet */
    bool choosing;       /* setting up the next game */
    uint8_t start;
    uint32_t token[LIFE_PLAYERS_MAX];
    int place_seat[AR_APP_ROOM_GUESTS_MAX];
    uint16_t visit[AR_APP_ROOM_GUESTS_MAX];

    /* Guest. */
    uint32_t own_token;
    bool was_joined;
    bool joining;
    char typed[AR_APP_ROOM_CODE_DIGITS + 1];

    /* How much each life changed a moment ago. */
    int16_t seen[LIFE_PLAYERS_MAX];
    int16_t before[LIFE_PLAYERS_MAX];
    int change_left_ms[LIFE_PLAYERS_MAX];

    /* The game of the table waits here, with its people. */
    life_game_t kept_game;
    life_times_t kept_times;
    life_seats_t kept_seats;
    uint8_t kept_seat_deck[LIFE_PLAYERS_MAX];

    const char *notice;  /* shown once */
    bool leave_armed;    /* the next tap leaves */
    lv_obj_t *chip[LIFE_PLAYERS_MAX];
    lv_obj_t *pass;
    lv_obj_t *ring;
    int ring_lit;        /* steps of the ring in the colour of the player */
} life_room_t;

typedef struct {
    life_game_t game;
    life_room_t room;
    life_seats_t seats;
    life_deck_t decks[LIFE_DECKS_MAX];
    uint8_t seat_deck[LIFE_PLAYERS_MAX];  /* deck + 1, or 0 */
    life_people_t people;
    uint8_t seat_person[LIFE_PLAYERS_MAX];  /* person + 1, or 0 */
    life_tally_t deck_tally[LIFE_DECKS_MAX];
    int person;              /* the one in the page */
    life_page_t person_back;
    char person_name[LIFE_NAME_MAX + 1];  /* before it was edited */
    /* As it was before the last game was counted: undoing the game that came
     * after it and ending it again must not count it twice. */
    struct {
        uint8_t id;  /* what that game carries in recorded, or 0 */
        int place;
        uint32_t number;
        life_people_t people;
        life_tally_t deck_tally[LIFE_DECKS_MAX];
    } counted;
    life_graph_t graph;
    lv_point_precise_t graph_points[LIFE_PLAYERS_MAX][LIFE_GRAPH_MAX + 1];
    life_page_t graph_back;
    bool face_players;   /* the pages of a player are turned to that player */
    bool one_life;       /* the table shows only the life of whose turn it is */
    int seats_turned;    /* how many places everyone moved, clockwise */
    life_times_t times;
    int second_ms;
    life_setup_t setup;
    bool paused;           /* no clock runs */
    uint32_t clock_turn;   /* the turn that turn_seconds belongs to */
    uint32_t turn_seconds;
    life_page_t rules_back;

    life_page_t page;
    lv_obj_t *page_box;
    lv_obj_t *dice;      /* while its page is open */
    int player;          /* the one who is lit, or LIFE_NOBODY */
    int menu_player;     /* the menu and its pages are turned to this one */
    bool hub_done;       /* what this press on the centre does is already done */
    int passed_left_ms;  /* tells whose turn it is now */

    int move_player;
    life_what_t move_what;
    int move_left_ms;    /* 0: no move in progress */

    int mode;             /* how the new game is played: LIFE_SOLO and the next ones */
    lv_obj_t *mode_card[3];
    int new_players;
    int new_start;
    int seating_facing;   /* how the page with the places is turned */
    bool seating_begins;  /* choosing the places begins the new game */
    int seating_turned;   /* what the pictures show; the new game takes it */
    bool seating_reversed;
    bool seating_pairs;
    bool seating_one;     /* the picture that is chosen */
    int seating_behind;   /* degrees the pictures still have to turn */
    lv_obj_t *seating_picture[2];
    lv_obj_t *seating_name[LIFE_PLAYERS_MAX];
    lv_obj_t *seating_life[LIFE_PLAYERS_MAX];

    /* The draw of who begins. */
    int spin_left;
    int begins_left_ms;

    int attack_from;
    unsigned attack_targets;
    int attack_amount;
    unsigned attack_kind;

    int told_winner;     /* the page of the end was already shown for this one */
    int win_left_ms;     /* until it opens by itself */
    int over_winner;     /* what it shows: player + 1, or 0 for a draw */
    int exact;           /* life being typed */

    life_page_t seat_back;
    int deck;            /* the one being edited */
    bool erase_armed;    /* the next tap erases it */
    char *text;          /* being typed */
    int text_max;
    const char *text_hint;
    life_page_t text_back;

    /* The table. */
    lv_obj_t *table;
    lv_obj_t *seat_life[LIFE_PLAYERS_MAX];
    lv_obj_t *seat_note[LIFE_PLAYERS_MAX];
    lv_obj_t *seat_name[LIFE_PLAYERS_MAX];
    lv_obj_t *seat_change[LIFE_PLAYERS_MAX];  /* in the place of the name for a moment */
    lv_obj_t *hub;
    lv_obj_t *hub_turn;
    lv_obj_t *hub_clock;
    uint8_t seat_look[LIFE_PLAYERS_MAX];
    lv_obj_t *seat_tile[LIFE_PLAYERS_MAX][LIFE_TILES_MAX];
    uint8_t seat_band[LIFE_PLAYERS_MAX][LIFE_TILES_MAX];  /* what each part of the edge shows, 0 for nothing */
    lv_point_t pressed_at;
    int drag_to;         /* player under the finger, LIFE_PLAYERS_MAX for all, or LIFE_NOBODY */
    bool dragging;
    life_what_t adjusted;  /* the only counter of its page */
    lv_obj_t *drag_line;   /* from who attacks to the finger */
    lv_point_precise_t drag_ends[2];
    life_what_t carried;  /* the monarchy or the initiative on its way to someone, or LIFE_TOTAL for none */
    lv_obj_t *carried_icon;
    lv_obj_t *seat_held[LIFE_PLAYERS_MAX][2];  /* both of them, beside the name of who has them */
    int hold_amount;     /* what this press adds while it lasts, or 0 */
    uint32_t hold_at;

    /* The other pages. */
    lv_obj_t *life;
    lv_obj_t *note;
    lv_obj_t *undo;
    lv_obj_t *arc;
    lv_obj_t *title;
    lv_obj_t *list;
    lv_obj_t *row_value[LIFE_ROWS_MAX];
    life_what_t row_what[LIFE_ROWS_MAX];
    int row_count;
    int focus;
    lv_obj_t *choice[LIFE_PLAYERS_MAX];
    lv_obj_t *option[3];
    lv_obj_t *swatch[LIFE_COLOR_COUNT];
} life_app_t;

#define LIFE_LOSS 0xFF8A80
#define LIFE_GAIN AR_COLOR_GREEN
#define LIFE_TURN 0x0A9B6E  /* under white text */

extern const uint32_t life_palette[LIFE_COLOR_COUNT];
lv_color_t life_seat_color(const life_app_t *app, int player);  /* under white text */
lv_color_t life_text_color(const life_app_t *app, int player);  /* the same, on black */
lv_color_t life_color_on_black(int color);
/* The name, or "J1" and "Jogador 1". */
const char *life_seat_short(const life_app_t *app, int player);
const char *life_seat_long(const life_app_t *app, int player);
/* Two letters of the name, never the same for two players, or "J1". */
#define LIFE_TAG_SIZE 4
void life_seat_tag(const life_app_t *app, int player, char tag[LIFE_TAG_SIZE]);

void life_open_page(ar_app_context_t *context, life_page_t page);
/* Changes the player who is lit. Close changes of the same thing are one move. */
void life_turn_value(ar_app_context_t *context, life_what_t what, int amount);
void life_save(ar_app_context_t *context);
void life_refresh(life_app_t *app);
/* Changes that do not depend on who is lit. */
void life_change(ar_app_context_t *context, int player, life_what_t what, int amount);
void life_apply_attack(ar_app_context_t *context, int from, unsigned targets, int amount, unsigned kind);
void life_apply_pass(ar_app_context_t *context);
void life_apply_day(ar_app_context_t *context);
/* Passes the turn, or asks the host to. */
void life_pass(ar_app_context_t *context);
/* Opens the attack of who is lit on target, or on the next one still in the game. */
void life_start_attack(ar_app_context_t *context, int target);

void life_set_text(lv_obj_t *label, const char *text);
void life_set_number(lv_obj_t *label, int number);
/* The marks of a player as icons and numbers, or words in the usual font. */
void life_show_marks(const life_app_t *app, lv_obj_t *label, int player, int most);
/* What life_show_marks shows. The table has its own place for what only one
 * player can hold. */
int life_shown_marks(const life_app_t *app, int player, life_what_t *marks, int most);
/* Damage from a commander says from whom, so it can go without the icon. */
void life_mark_text(const life_app_t *app, int player, life_what_t what, bool icon, char *text, size_t size);
lv_color_t life_mark_color(const life_app_t *app, life_what_t what);
void life_show_words(lv_obj_t *label, const char *text, const lv_font_t *font);
/* How much life the move in progress took from or gave to this player. */
int life_move_change(const life_app_t *app, int player);

/* The end of a game. winner: player + 1, or 0 for a draw. */
void life_record(ar_app_context_t *context, int winner);
void life_end_work(ar_app_context_t *context, int passed_ms);
void life_over_build(ar_app_context_t *context, lv_obj_t *box, lv_event_cb_t on_back, lv_event_cb_t on_again);
void life_over_refresh(life_app_t *app);
void life_over_knob(life_app_t *app, int detents);
/* Takes this name out of the last games. */
void life_records_forget(ar_app_context_t *context, const char *name);
void life_past_build(ar_app_context_t *context, lv_obj_t *box);

/* Who plays often, and their results. */
void life_people_load(ar_app_context_t *context);  /* after the seats */
void life_seat_people_save(ar_app_context_t *context);
void life_person_keep(ar_app_context_t *context, int player);  /* the colour and the deck of this seat are now of its person */
void life_people_count(ar_app_context_t *context, int winner);
void life_people_forget_deck(ar_app_context_t *context, int deck);
void life_person_typed(ar_app_context_t *context);
life_page_t life_person_named(ar_app_context_t *context);  /* the typing ended; returns where to go */
void life_people_build(ar_app_context_t *context, lv_obj_t *box);
void life_person_build(ar_app_context_t *context, lv_obj_t *box);
void life_scores_build(ar_app_context_t *context, lv_obj_t *box);

/* The life during the game. */
void life_graph_restart(life_app_t *app);
void life_graph_load(ar_app_context_t *context);  /* after the times */
void life_graph_second(ar_app_context_t *context);
void life_open_graph(lv_event_t *event);
void life_graph_build(ar_app_context_t *context, lv_obj_t *box);

/* The clock, the match and the house rules. */
void life_setup_load(ar_app_context_t *context);
void life_setup_use(ar_app_context_t *context);  /* saves it, and the game follows it */
bool life_clock_limited(const life_app_t *app);
void life_clock_restart(life_app_t *app);
void life_clock_second(life_app_t *app);
/* The time of the game, or what is left. Returns the colour. */
uint32_t life_clock_show(const life_app_t *app, char *text, size_t size);
void life_rules_build(ar_app_context_t *context, lv_obj_t *box);
void life_rules_refresh(life_app_t *app);
void life_rules_knob(ar_app_context_t *context, int detents);

/* A life typed in, as one move. */
#define LIFE_NOT_TYPED -1
void life_set_exact(ar_app_context_t *context, int player, int life);
void life_exact_build(ar_app_context_t *context, lv_obj_t *box);
void life_exact_refresh(life_app_t *app);
void life_exact_knob(life_app_t *app, int detents);

/* Parts of a page. */
int life_index_of(lv_event_t *event);  /* the number a button carries */
/* Two buttons side by side at the bottom. Returns the label of the first. */
lv_obj_t *life_add_bottom(ar_app_context_t *context, lv_obj_t *box, const char *left, lv_event_cb_t on_left,
                          const char *right, lv_event_cb_t on_right);
/* A round "-" or "+". The button carries step; on_step gets every event. */
lv_obj_t *life_add_step(ar_app_context_t *context, lv_obj_t *box, int step, int x, int y, lv_event_cb_t on_step);
/* How much this event of that button changes: one with a tap, more while held, or 0. */
int life_step_of(life_app_t *app, lv_event_t *event, int held);
/* Keys 0 to 9, and 10 to erase. */
void life_add_digits(ar_app_context_t *context, lv_obj_t *box, lv_event_cb_t on_key);
void life_add_done(ar_app_context_t *context, lv_obj_t *box, const char *text, lv_event_cb_t on_clicked);
void life_start_list(life_app_t *app, lv_obj_t *box, const char *title);

/* The table shows one life at a time: the page of a room, for whose turn it is. */
bool life_shows_one(const life_app_t *app);

/* The room. */
bool life_in_room(const life_app_t *app);
void life_room_work(ar_app_context_t *context);  /* every LIFE_ROOM_MS */
void life_room_changed(life_app_t *app);         /* the game of this room changed here */
int life_room_change(const life_app_t *app, int player);
void life_room_ask_add(ar_app_context_t *context, life_what_t what, int amount);
void life_room_ask_attack(ar_app_context_t *context, unsigned targets, int amount, unsigned kind);
void life_room_ask_pass(ar_app_context_t *context);
void life_room_ask_day(ar_app_context_t *context);
void life_room_build(ar_app_context_t *context, lv_obj_t *box);
void life_code_build(ar_app_context_t *context, lv_obj_t *box);
void life_code_refresh(life_app_t *app);
void life_mine_build(ar_app_context_t *context, lv_obj_t *box);
void life_mine_refresh(life_app_t *app);
void life_mine_refresh_clock(life_app_t *app);
void life_undo_here(lv_event_t *event);
void life_undo_move(ar_app_context_t *context);
void life_edit_seat(lv_event_t *event);
bool life_alone(const life_app_t *app);

/* What the keyboard here can type, and ends inside size. */
bool life_text_valid(const char *text, size_t size);
bool life_seats_valid(const life_seats_t *seats);

/* Name, colour and deck of each player. */
void life_seats_load(ar_app_context_t *context);
/* What to call the deck and the commander, or NULL when there is none. */
const char *life_deck_of(const life_app_t *app, int player);
const char *life_deck_title(const life_deck_t *deck);
void life_seats_save(ar_app_context_t *context);
/* Whoever had this colour gets the one player had. */
void life_take_color(life_app_t *app, int player, int color);
/* A row that carries value, with a mark when it is the one in use. */
lv_obj_t *life_add_choice_row(ar_app_context_t *context, const char *text, int value, bool chosen, lv_event_cb_t on_clicked);
void life_open_text(ar_app_context_t *context, char *text, int most, const char *hint);
const char *life_commander_of(const life_app_t *app, int player);
void life_set_color(ar_app_context_t *context, int color);
void life_seat_build(ar_app_context_t *context, lv_obj_t *box);
void life_seat_refresh(life_app_t *app);
void life_text_build(ar_app_context_t *context, lv_obj_t *box);
void life_text_refresh(life_app_t *app);
void life_decks_build(ar_app_context_t *context, lv_obj_t *box);
void life_deck_build(ar_app_context_t *context, lv_obj_t *box);

/* Where everyone sits around the device. */
typedef struct {
    int players;
    bool pairs;   /* two per side */
    int turned;   /* how many places everyone moved, clockwise */
} life_places_t;
life_places_t life_places(const life_app_t *app);
/* Which way this player reads: degrees clockwise. */
int life_facing(life_places_t places, int player);
void life_table_build(ar_app_context_t *context, lv_obj_t *box);
void life_table_refresh(life_app_t *app);
void life_table_refresh_clock(life_app_t *app);
/* The two ways to use the table, as pictures with the life of each player; the
 * button carries one of these. The pictures match the table even when the page
 * is turned by this many degrees. */
enum { LIFE_ALL_LIVES, LIFE_ONE_LIFE };
/* Marks which picture is chosen. */
void life_seating_refresh(life_app_t *app);
void life_seating_turn(life_app_t *app, int detents);
void life_seating_build(ar_app_context_t *context, lv_obj_t *box, int facing, lv_event_cb_t on_chosen);
