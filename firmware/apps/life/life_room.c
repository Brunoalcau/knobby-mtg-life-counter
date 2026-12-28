#include "life_app.h"

#include <string.h>

/* One device for each player. The host has the game and sends all of it after
 * every change; the others only ask for changes and show what comes back. So
 * there is never a second version of the game to put together.
 *
 * Whoever has the code can send anything: each side checks every message, and
 * a guest can only touch what is its own. Names of the others are personal
 * data: they are shown, never saved, and forgotten when the room ends. */

#define SEND_AGAIN_MS 2000    /* even without a change: shows that the host is there */
#define ASK_AGAIN_MS 5000     /* nothing from the host for this long */
#define STEP_MOST 99
#define HOLD_AMOUNT 10
#define HOLD_AGAIN_MS 600

#define PROTOCOL 2  /* changes with what is saved of a game */
enum { SAY_HELLO = 'H', SAY_ADD = 'A', SAY_ATTACK = 'K', SAY_PASS = 'P', SAY_DAY = 'D',  /* to the host */
       SAY_GAME = 'G', SAY_NO = 'N', SAY_END = 'E' };                                    /* to a guest */

/* The two devices have the same byte order and the same alignment. */
typedef struct {
    uint8_t type;
    uint8_t protocol;
    uint8_t color;
    char name[LIFE_NAME_MAX + 1];
    uint32_t token;  /* made up for this room: who comes back gets the same seat */
} hello_t;
_Static_assert(sizeof(hello_t) == 16, "the same in every device");

typedef struct {
    uint8_t type;
    uint8_t what;     /* of an attack: the kind */
    int8_t amount;
    uint8_t targets;  /* of an attack */
} request_t;
_Static_assert(sizeof(request_t) == 4, "the same in every device");

typedef struct {
    uint8_t type;
    uint8_t protocol;
    uint8_t seat;     /* of who receives it */
    uint8_t playing;
    uint8_t present;  /* one bit per seat */
    uint8_t number;   /* of this game in the room */
    uint8_t unused[2];
    life_state_t state;
    life_times_t times;
    life_seats_t seats;
} game_message_t;
_Static_assert(sizeof(life_seats_t) == 41 && sizeof(life_times_t) == 20, "the same in every device");
_Static_assert(sizeof(game_message_t) <= AR_APP_ROOM_MESSAGE_MAX, "must fit in one message");

/* ---------- what was on the table before ---------- */

static void keep_table(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;

    if (app->game.now.players > 0) life_save(context);
    room->kept_game = app->game;
    room->kept_times = app->times;
    room->kept_seats = app->seats;
    memcpy(room->kept_seat_deck, app->seat_deck, sizeof(room->kept_seat_deck));
    memset(&app->game, 0, sizeof(app->game));
    memset(&app->times, 0, sizeof(app->times));
    memset(app->seat_deck, 0, sizeof(app->seat_deck));
    app->move_left_ms = 0;
    app->begins_left_ms = 0;
    app->spin_left = 0;
    app->paused = false;
}

static void restore_table(life_app_t *app)
{
    life_room_t *room = &app->room;

    if (room->role != LIFE_NO_ROOM) {
        app->game = room->kept_game;
        app->times = room->kept_times;
        app->seats = room->kept_seats;
        memcpy(app->seat_deck, room->kept_seat_deck, sizeof(app->seat_deck));
    }
    /* With this the names of the others are gone. */
    memset(room, 0, sizeof(*room));
    app->player = LIFE_NOBODY;
    app->move_left_ms = 0;
    app->begins_left_ms = 0;
}

static void leave(ar_app_context_t *context, const char *notice)
{
    life_app_t *app = ar_app_data(context);
    ar_app_room_t link;

    if (app->room.role == LIFE_ROOM_HOST) {
        ar_app_room_status(context, &link);
        for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
            if (link.visit[i] != 0) ar_app_room_send(context, i, &(uint8_t){SAY_END}, 1);
        }
    }
    ar_app_room_close(context);
    restore_table(app);
    app->room.notice = notice;
    if (notice != NULL) life_open_page(context, PAGE_ROOM);
    else life_open_page(context, app->game.now.players > 0 ? PAGE_TABLE : PAGE_MODE);
}

/* ---------- shared by both sides ---------- */

bool life_in_room(const life_app_t *app)
{
    return app->room.role != LIFE_NO_ROOM;
}

static bool is_there(const life_app_t *app, int seat)
{
    return app->room.present >> seat & 1;
}

/* Whoever arrives during a game waits for the next one. */
static bool plays(const life_app_t *app, int seat)
{
    return app->room.playing && seat < app->game.now.players;
}

static uint32_t new_token(void)
{
    return (uint32_t)(ar_app_random(0xFFFF) + 1) << 16 | (uint32_t)ar_app_random(0x10000);
}

/* Shows for a moment how much each life changed, whoever changed it. */
static void note_changes(life_app_t *app)
{
    life_room_t *room = &app->room;

    for (int i = 0; i < app->game.now.players; i++) {
        int life = app->game.now.life[i];
        if (life == room->seen[i]) continue;
        if (room->change_left_ms[i] <= 0) room->before[i] = room->seen[i];
        room->change_left_ms[i] = LIFE_MOVE_MS;
        room->seen[i] = (int16_t)life;
    }
}

int life_room_change(const life_app_t *app, int player)
{
    return app->room.change_left_ms[player] > 0 ? app->game.now.life[player] - app->room.before[player] : 0;
}

static void game_began(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;

    memset(room->change_left_ms, 0, sizeof(room->change_left_ms));
    memcpy(room->seen, app->game.now.life, sizeof(room->seen));
    app->move_left_ms = 0;
    app->begins_left_ms = LIFE_MOVE_MS;
    app->player = room->seat;
    life_open_page(context, PAGE_TABLE);
}

/* Who is in the room is only shown in its page. */
static void show_people(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);

    if (app->page == PAGE_ROOM) life_open_page(context, PAGE_ROOM);
    else life_refresh(ar_app_data(context));
}

/* ---------- host ---------- */

void life_room_changed(life_app_t *app)
{
    app->room.changed = true;
    note_changes(app);
}

static int free_color(const life_app_t *app, int wanted, int seat)
{
    for (int i = 0; i < LIFE_COLOR_COUNT; i++) {
        int color = (wanted + i) % LIFE_COLOR_COUNT;
        bool taken = false;
        for (int other = 0; other < LIFE_PLAYERS_MAX; other++) taken |= other != seat && app->seats.color[other] == color;
        if (!taken) return color;
    }
    return wanted;
}

/* An empty seat still has a colour, and no two are the same. */
static void sit(life_app_t *app, int seat, const char *name, int color, uint32_t token)
{
    app->room.token[seat] = token;
    lv_snprintf(app->seats.name[seat], sizeof(app->seats.name[seat]), "%s", name);
    app->seats.color[seat] = (uint8_t)free_color(app, color, seat);
}

static void stand_up(life_app_t *app, int seat)
{
    app->room.token[seat] = 0;
    memset(app->seats.name[seat], 0, sizeof(app->seats.name[seat]));
}

static int find_seat(const life_app_t *app, uint32_t token)
{
    for (int seat = 1; seat < LIFE_PLAYERS_MAX; seat++) {
        if (app->room.token[seat] == token) return seat;
    }
    /* A device that was turned off in between, or someone new. After the seats
     * of this game, one waits for the next. */
    for (int seat = 1; seat < LIFE_PLAYERS_MAX; seat++) {
        if (!is_there(app, seat)) return seat;
    }
    return LIFE_NOBODY;
}

static void find_who_is_there(life_app_t *app)
{
    app->room.present = 1u << app->room.seat;
    for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
        if (app->room.place_seat[i] != LIFE_NOBODY) app->room.present |= (uint8_t)(1u << app->room.place_seat[i]);
    }
}

static void hear_hello(ar_app_context_t *context, int place, const void *message, size_t size)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    hello_t hello;

    if (size != sizeof(hello)) return;
    memcpy(&hello, message, sizeof(hello));
    if (hello.protocol != PROTOCOL || hello.token == 0 || hello.color >= LIFE_COLOR_COUNT || !life_text_valid(hello.name, sizeof(hello.name))) {
        ar_app_room_send(context, place, &(uint8_t){SAY_NO}, 1);
        return;
    }
    int seat = room->place_seat[place];
    if (seat == LIFE_NOBODY || room->token[seat] != hello.token) seat = find_seat(app, hello.token);
    if (seat == LIFE_NOBODY) {
        ar_app_room_send(context, place, &(uint8_t){SAY_NO}, 1);
        return;
    }
    /* The same one may be back before the old link is known to be dead. */
    for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
        if (room->place_seat[i] == seat) room->place_seat[i] = LIFE_NOBODY;
    }
    room->place_seat[place] = seat;
    sit(app, seat, hello.name, hello.color, hello.token);
    find_who_is_there(app);
    room->changed = true;
    show_people(context);
}

static void hear_request(ar_app_context_t *context, int seat, const void *message, size_t size)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    request_t request;

    if (size != sizeof(request) || !plays(app, seat)) return;
    memcpy(&request, message, sizeof(request));
    switch (request.type) {
    case SAY_ADD:
        if (request.what >= LIFE_MANA || request.amount < -STEP_MOST || request.amount > STEP_MOST) return;
        life_change(context, seat, (life_what_t)request.what, request.amount);
        break;
    case SAY_ATTACK:
        if (request.amount == 0 || request.amount < -LIFE_COUNT_MAX || request.amount > LIFE_COUNT_MAX ||
            request.what >> LIFE_ATTACK_KINDS != 0 || (request.amount < 0 && request.what != 0) || request.targets >> now->players != 0) return;
        if ((request.targets & ~(1u << seat)) == 0) return;
        life_apply_attack(context, seat, request.targets, request.amount, request.what);
        break;
    case SAY_PASS:
        if (now->turn_player != seat) return;
        life_apply_pass(context);
        break;
    case SAY_DAY:
        life_apply_day(context);
        break;
    default:
        return;
    }
    life_refresh(app);
}

static void send_game(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    game_message_t message = {
        .type = SAY_GAME, .protocol = PROTOCOL, .present = room->present, .number = room->number,
        .state = app->game.now, .times = app->times, .seats = app->seats,
    };

    for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
        if (room->place_seat[i] == LIFE_NOBODY) continue;
        message.seat = (uint8_t)room->place_seat[i];
        message.playing = plays(app, message.seat);
        ar_app_room_send(context, i, &message, sizeof(message));
    }
    room->changed = false;
    room->quiet_ms = 0;
}

/* Who comes and goes. */
static void watch_places(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    bool someone_left = false;

    for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
        if (room->link.visit[i] == room->visit[i]) continue;
        room->visit[i] = room->link.visit[i];
        int seat = room->place_seat[i];
        room->place_seat[i] = LIFE_NOBODY;
        if (seat == LIFE_NOBODY) continue;
        /* During a game the seat waits for its owner. */
        if (!plays(app, seat)) stand_up(app, seat);
        someone_left = true;
    }
    if (!someone_left) return;
    find_who_is_there(app);
    room->changed = true;
    show_people(context);
}

static void work_as_host(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    uint8_t message[AR_APP_ROOM_MESSAGE_MAX];
    size_t size;
    int place;

    if (room->link.state == AR_APP_ROOM_FAILED) {
        leave(context, "Não deu para criar a sala");
        return;
    }
    watch_places(context);
    while ((size = ar_app_room_receive(context, &place, message)) > 0) {
        if (message[0] == SAY_HELLO) hear_hello(context, place, message, size);
        else if (room->place_seat[place] != LIFE_NOBODY) hear_request(context, room->place_seat[place], message, size);
    }
    room->quiet_ms += LIFE_ROOM_MS;
    if (room->changed || room->quiet_ms >= SEND_AGAIN_MS) send_game(context);
}

static void open_room(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;

    memset(room, 0, sizeof(*room));
    keep_table(context);
    room->role = LIFE_ROOM_HOST;
    room->start = LIFE_ROOM_START;
    for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) room->place_seat[i] = LIFE_NOBODY;
    for (int seat = 1; seat < LIFE_PLAYERS_MAX; seat++) stand_up(app, seat);
    room->token[0] = new_token();
    find_who_is_there(app);
    ar_app_room_open(context);
    ar_app_room_status(context, &room->link);
    life_open_page(context, PAGE_ROOM);
}

/* Who is there now, without empty seats in the middle. */
static void begin(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    int players = 0;

    for (int seat = 0; seat < LIFE_PLAYERS_MAX; seat++) {
        if (!is_there(app, seat)) continue;
        if (seat != players) {
            uint8_t color = app->seats.color[players];
            memcpy(app->seats.name[players], app->seats.name[seat], sizeof(app->seats.name[0]));
            app->seats.color[players] = app->seats.color[seat];
            app->seats.color[seat] = color;
            room->token[players] = room->token[seat];
            for (int i = 0; i < AR_APP_ROOM_GUESTS_MAX; i++) {
                if (room->place_seat[i] == seat) room->place_seat[i] = players;
            }
        }
        players++;
    }
    for (int seat = players; seat < LIFE_PLAYERS_MAX; seat++) stand_up(app, seat);
    find_who_is_there(app);
    memset(&app->game, 0, sizeof(app->game));
    memset(&app->times, 0, sizeof(app->times));
    life_new_game(&app->game, players, room->start, ar_app_random(players));
    life_use_rules(&app->game, &app->setup.rules);
    room->playing = true;
    room->choosing = false;
    room->number++;
    room->changed = true;
    game_began(context);
}

/* ---------- guest ---------- */

static void say_hello(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    const life_seats_t *own = &app->room.kept_seats;
    hello_t hello = {.type = SAY_HELLO, .protocol = PROTOCOL, .color = own->color[0], .token = app->room.own_token};

    memcpy(hello.name, own->name[0], sizeof(hello.name));
    app->room.quiet_ms = 0;
    ar_app_room_send(context, 0, &hello, sizeof(hello));
}

static void ask(ar_app_context_t *context, request_t request)
{
    ar_app_room_send(context, 0, &request, sizeof(request));
}

void life_room_ask_add(ar_app_context_t *context, life_what_t what, int amount)
{
    ask(context, (request_t){.type = SAY_ADD, .what = (uint8_t)what, .amount = (int8_t)LV_CLAMP(-STEP_MOST, amount, STEP_MOST)});
}

void life_room_ask_attack(ar_app_context_t *context, unsigned targets, int amount, unsigned kind)
{
    ask(context, (request_t){.type = SAY_ATTACK, .what = (uint8_t)kind, .amount = (int8_t)amount, .targets = (uint8_t)targets});
}

void life_room_ask_pass(ar_app_context_t *context) { ask(context, (request_t){.type = SAY_PASS}); }
void life_room_ask_day(ar_app_context_t *context) { ask(context, (request_t){.type = SAY_DAY}); }

static void hear_game(ar_app_context_t *context, const void *received, size_t size)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    game_message_t message;

    if (size != sizeof(message)) return;
    memcpy(&message, received, sizeof(message));
    if (message.protocol != PROTOCOL || message.playing > 1 || message.seat >= LIFE_PLAYERS_MAX || !life_seats_valid(&message.seats)) return;
    if (message.playing && (!life_state_valid(&message.state) || message.seat >= message.state.players)) return;

    bool began = message.playing && (!room->playing || message.number != room->number);
    bool people = message.playing != room->playing || message.present != room->present || message.seat != room->seat ||
                  memcmp(&message.seats, &app->seats, sizeof(app->seats)) != 0;
    room->quiet_ms = 0;
    room->seat = message.seat;
    room->playing = message.playing;
    room->present = message.present;
    room->number = message.number;
    app->seats = message.seats;
    if (!room->playing) {
        if (people) show_people(context);
        return;
    }
    app->player = room->seat;
    app->game.now = message.state;
    app->times = message.times;
    if (began) {
        game_began(context);
        return;
    }
    note_changes(app);
    if (people) show_people(context);
    else life_refresh(app);
}

static void work_as_guest(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    uint8_t message[AR_APP_ROOM_MESSAGE_MAX];
    size_t size;
    int place;

    while ((size = ar_app_room_receive(context, &place, message)) > 0) {
        if (message[0] == SAY_GAME) {
            hear_game(context, message, size);
        } else if (message[0] == SAY_END) {
            leave(context, "A sala terminou");
            return;
        } else if (message[0] == SAY_NO) {
            leave(context, "Não deu para entrar");
            return;
        }
    }
    bool joined = room->link.state == AR_APP_ROOM_JOINED;
    room->quiet_ms += LIFE_ROOM_MS;
    if (joined && (!room->was_joined || room->quiet_ms >= ASK_AGAIN_MS)) say_hello(context);
    if (joined != room->was_joined) {
        room->was_joined = joined;
        show_people(context);
    }
}

static void work_on_joining(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;

    switch (room->link.state) {
    case AR_APP_ROOM_JOINING: return;
    case AR_APP_ROOM_JOINED:
        memset(room, 0, sizeof(*room));
        keep_table(context);
        room->role = LIFE_ROOM_GUEST;
        room->own_token = new_token();
        room->link.state = AR_APP_ROOM_JOINED;
        for (int seat = 0; seat < LIFE_PLAYERS_MAX; seat++) stand_up(app, seat);
        room->was_joined = true;
        say_hello(context);
        life_open_page(context, PAGE_ROOM);
        return;
    case AR_APP_ROOM_WRONG_CODE: room->notice = "Código errado"; break;
    case AR_APP_ROOM_FULL: room->notice = "A sala está cheia"; break;
    case AR_APP_ROOM_NOT_FOUND: room->notice = "Sala não encontrada"; break;
    default: room->notice = "Não deu para entrar"; break;
    }
    ar_app_room_close(context);
    room->joining = false;
    memset(room->typed, 0, sizeof(room->typed));
    if (app->page == PAGE_ROOM_CODE) life_refresh(app);
}

void life_room_work(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    bool ended = false;

    if (room->role == LIFE_NO_ROOM && !room->joining) return;
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (room->change_left_ms[i] > 0) ended |= (room->change_left_ms[i] -= LIFE_ROOM_MS) <= 0;
    }
    if (ended) life_refresh(app);
    ar_app_room_state_t before = room->link.state;
    ar_app_room_status(context, &room->link);
    if (room->role == LIFE_ROOM_HOST) {
        if (before != room->link.state) show_people(context);
        work_as_host(context);
    } else if (room->role == LIFE_ROOM_GUEST) {
        work_as_guest(context);
    } else {
        work_on_joining(context);
    }
}

/* ---------- the page of the room ---------- */

static void on_open(lv_event_t *event) { open_room(lv_event_get_user_data(event)); }
static void on_back(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->game.now.players > 0 ? PAGE_MENU : PAGE_MODE);
}

static void on_join(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    memset(&app->room, 0, sizeof(app->room));
    life_open_page(context, PAGE_ROOM_CODE);
}

static void on_own_name(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->player = 0;
    app->seat_back = PAGE_ROOM;
    life_open_page(context, PAGE_SEAT);
}

/* One tap must not end the game of everyone. */
static void on_leave_room(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (!app->room.leave_armed) {
        app->room.leave_armed = true;
        life_open_page(context, PAGE_ROOM);
        return;
    }
    leave(context, NULL);
}

static void on_start_life(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    app->room.start = (uint8_t)life_index_of(event);
    life_open_page(context, PAGE_ROOM);
}

static int people_there(const life_app_t *app)
{
    int count = 0;
    for (int seat = 0; seat < LIFE_PLAYERS_MAX; seat++) count += is_there(app, seat);
    return count;
}

static void on_begin(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    if (people_there(ar_app_data(context)) >= 2) begin(context);
}

static void on_game(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_TABLE); }

static void build_entrance(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const char *notice = app->room.notice;
    lv_obj_t *text = ar_ui_label(box, notice != NULL ? notice : "Um aparelho por pessoa.\nTodos veem seu nome e vida.", &ar_font_16,
                                 notice != NULL ? AR_COLOR_YELLOW : AR_COLOR_MUTED);

    app->room.notice = NULL;
    ar_ui_title(box, "Sala");
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_CENTER, 0, -84);
    lv_obj_align(ar_ui_pill(box, 220, "Criar sala", on_open, context), LV_ALIGN_CENTER, 0, -30);
    lv_obj_align(ar_ui_pill(box, 220, "Entrar com código", on_join, context), LV_ALIGN_CENTER, 0, 22);
    lv_obj_align(ar_ui_pill(box, 160, "Meu nome", on_own_name, context), LV_ALIGN_CENTER, 0, 74);
    life_add_done(context, box, "Voltar", on_back);
}

static void add_people(const life_app_t *app, lv_obj_t *box, int y)
{
    int count = 0;
    int index = 0;

    for (int seat = 0; seat < LIFE_PLAYERS_MAX; seat++) count += is_there(app, seat) || plays(app, seat);
    for (int seat = 0; seat < LIFE_PLAYERS_MAX; seat++) {
        bool there = is_there(app, seat);
        if (!there && !plays(app, seat)) continue;
        lv_obj_t *name = ar_ui_label(box, life_seat_long(app, seat), &ar_font_16, 0);
        lv_obj_set_style_text_color(name, there ? life_text_color(app, seat) : lv_color_hex(AR_COLOR_DISABLED), 0);
        /* Two per line; the last one alone goes to the middle. */
        int x = index == count - 1 && index % 2 == 0 ? 0 : index % 2 == 0 ? -60 : 60;
        lv_obj_align(name, LV_ALIGN_CENTER, x, y + index / 2 * 26);
        index++;
    }
}

void life_room_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_room_t *room = &app->room;
    bool host = room->role == LIFE_ROOM_HOST;
    bool sets_up = host && (!room->playing || room->choosing);
    int people = people_there(app);
    const char *text;

    if (room->role == LIFE_NO_ROOM) {
        build_entrance(context, box);
        return;
    }
    ar_ui_title(box, host ? "Código da sala" : "Sala");
    if (host && room->link.state == AR_APP_ROOM_OPEN) {
        char code[AR_APP_ROOM_CODE_DIGITS + 2];
        lv_snprintf(code, sizeof(code), "%.4s %s", room->link.code, room->link.code + 4);
        lv_obj_align(ar_ui_label(box, code, &ar_font_32, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -92);
    }
    add_people(app, box, host ? -52 : -70);
    if (host && room->link.state != AR_APP_ROOM_OPEN) text = "Abrindo a sala...";
    else if (!host && !room->was_joined) text = "Sem contato. Tentando de novo...";
    else if (room->leave_armed) text = host ? "A partida acaba para todos." : "Você sai da partida.";
    else if (host && people < 2) text = "Esperando alguém entrar";
    else if (sets_up) text = "Vida inicial";
    else text = room->playing ? "Partida em andamento" : "Esperando começar";
    lv_obj_align(ar_ui_label(box, text, &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 12);
    for (int i = 0; sets_up && i < 3; i++) {
        static const uint8_t starts[] = {20, 30, 40};
        char number[8];
        lv_snprintf(number, sizeof(number), "%d", starts[i]);
        lv_obj_t *choice = ar_ui_pill(box, 76, number, on_start_life, context);
        lv_obj_set_user_data(choice, (void *)(intptr_t)starts[i]);
        lv_obj_set_style_bg_color(choice, lv_color_hex(starts[i] == room->start ? AR_COLOR_PURPLE : AR_COLOR_SURFACE), 0);
        lv_obj_align(choice, LV_ALIGN_CENTER, (i - 1) * 84, 56);
    }
    const char *leave_text = room->leave_armed ? "Confirmar" : host ? "Encerrar" : "Sair";
    if (sets_up) {
        life_add_bottom(context, box, leave_text, on_leave_room, "Começar", on_begin);
        if (people < 2) lv_obj_set_style_text_color(lv_obj_get_child(lv_obj_get_child(box, -1), 0), lv_color_hex(AR_COLOR_DISABLED), 0);
    } else if (room->playing) {
        life_add_bottom(context, box, leave_text, on_leave_room, "Partida", on_game);
    } else {
        life_add_done(context, box, leave_text, on_leave_room);
    }
}

/* ---------- typing the code ---------- */

#define KEY_ERASE 10

static void on_digit(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    int length = (int)strlen(room->typed);
    int key = life_index_of(event);

    if (room->joining) return;
    room->notice = NULL;
    if (key == KEY_ERASE) {
        if (length > 0) room->typed[length - 1] = '\0';
    } else if (length < AR_APP_ROOM_CODE_DIGITS) {
        room->typed[length] = (char)('0' + key);
        room->typed[length + 1] = '\0';
        if (length + 1 == AR_APP_ROOM_CODE_DIGITS) {
            room->joining = true;
            ar_app_room_join(context, room->typed);
        }
    }
    life_refresh(app);
}

static void on_cancel_code(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    ar_app_room_close(context);
    memset(&app->room, 0, sizeof(app->room));
    life_open_page(context, PAGE_ROOM);
}

void life_code_refresh(life_app_t *app)
{
    const life_room_t *room = &app->room;
    char text[AR_APP_ROOM_CODE_DIGITS + 2] = "";
    int length = (int)strlen(room->typed);

    for (int i = 0, used = 0; i < length; i++) {
        if (i == 4) text[used++] = ' ';
        text[used++] = room->typed[i];
        text[used] = '\0';
    }
    if (room->joining) life_show_words(app->title, "Entrando...", &ar_font_22);
    else if (length > 0) life_show_words(app->title, text, &ar_font_32);
    else life_show_words(app->title, room->notice != NULL ? room->notice : "Código da sala", &ar_font_22);
    lv_obj_set_style_text_color(app->title, lv_color_hex(length > 0 ? AR_COLOR_TEXT : room->notice != NULL ? AR_COLOR_YELLOW : AR_COLOR_MUTED), 0);
}

void life_add_digits(ar_app_context_t *context, lv_obj_t *box, lv_event_cb_t on_key)
{
    static const uint8_t keys[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, KEY_ERASE, 0};

    for (int i = 0; i < (int)sizeof(keys); i++) {
        char digit[2] = {(char)('0' + keys[i]), '\0'};
        bool erases = keys[i] == KEY_ERASE;
        lv_obj_t *key = ar_ui_pill(box, 76, erases ? AR_ICON_BACKSPACE : digit, on_key, context);
        lv_obj_set_user_data(key, (void *)(intptr_t)keys[i]);
        lv_obj_set_style_text_font(lv_obj_get_child(key, 0), erases ? &ar_icons_16 : &ar_font_22, 0);
        lv_obj_align(key, LV_ALIGN_CENTER, (i % 3 - 1) * 84, i / 3 * 49 - 78);
    }
}

void life_code_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);

    app->title = ar_ui_label(box, "", &ar_font_22, AR_COLOR_MUTED);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, -124);
    life_add_digits(context, box, on_digit);
    life_add_done(context, box, "Voltar", on_cancel_code);
}

/* ---------- the game, seen by one player ---------- */

/* Without a room, the device belongs to whose turn it is. */
static int own_seat(const life_app_t *app)
{
    return life_in_room(app) ? app->room.seat : app->game.now.turn_player;
}

#define MINE_LIFE_Y (-4)
#define RING_RADIUS 112
#define RING_WIDTH 10
#define RING_STEPS 27
#define AROUND 147       /* the buttons and the others, between the ring and the edge */
#define OTHER_SIZE 56

/* On a circle around the middle, in degrees clockwise from the right. */
static void put_around(lv_obj_t *object, int angle)
{
    lv_obj_align(object, LV_ALIGN_CENTER, AROUND * lv_trigo_cos((int16_t)angle) / LV_TRIGO_SIN_MAX,
                 AROUND * lv_trigo_sin((int16_t)angle) / LV_TRIGO_SIN_MAX);
}

static void on_menu(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MENU); }
static void on_counters(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_COUNTERS); }
static void on_marks(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_what_t mark;
    life_open_page(context, life_marks(&app->game.now, own_seat(app), &mark, 1) > 0 ? PAGE_MARKS : PAGE_COUNTERS);
}

static void on_attack(lv_event_t *event) { life_start_attack(lv_event_get_user_data(event), LIFE_NOBODY); }
/* In a room the others look after their own life; here it has to be opened. */
static void on_other(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (life_in_room(app)) {
        life_start_attack(context, life_index_of(event));
        return;
    }
    app->player = life_index_of(event);
    life_open_page(context, PAGE_PLAYER);
}

static void on_pass(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    if (app->paused) {
        app->paused = false;
        life_refresh(app);
        return;
    }
    if (app->game.now.turn_player == own_seat(app)) life_pass(context);
}

static void on_exact(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_EXACT); }

static void on_step(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    int amount = life_step_of(ar_app_data(context), event, HOLD_AMOUNT);

    if (amount != 0) life_turn_value(context, LIFE_TOTAL, amount);
}

int life_step_of(life_app_t *app, lv_event_t *event, int held)
{
    int step = life_index_of(event);

    switch (lv_event_get_code(event)) {
    case LV_EVENT_SHORT_CLICKED: return step;
    case LV_EVENT_LONG_PRESSED_REPEAT:
        if (lv_tick_elaps(app->hold_at) < HOLD_AGAIN_MS) return 0;
        /* fall through */
    case LV_EVENT_LONG_PRESSED:
        app->hold_at = lv_tick_get();
        return step * held;
    default: return 0;
    }
}

lv_obj_t *life_add_step(ar_app_context_t *context, lv_obj_t *box, int step, int x, int y, lv_event_cb_t on_step)
{
    lv_obj_t *area = ar_ui_box(box, 64, 64);

    lv_obj_set_clickable(area, true);
    lv_obj_set_user_data(area, (void *)(intptr_t)step);
    lv_obj_add_event_cb(area, on_step, LV_EVENT_ALL, context);
    lv_obj_align(area, LV_ALIGN_CENTER, x, y);
    lv_obj_t *circle = ar_ui_circle(area, 38, AR_COLOR_SURFACE);
    lv_obj_center(circle);
    lv_obj_center(ar_ui_label(circle, step < 0 ? "-" : "+", &ar_font_32, AR_COLOR_TEXT));
    return area;
}

/* How much of the first life is left, in steps, and the edge in the colour of
 * the player. The ring is open at the bottom, where the turn is written. */
static void on_draw_mine(lv_event_t *event)
{
    const life_app_t *app = ar_app_data(lv_event_get_user_data(event));
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_draw_arc_dsc_t arc;
    lv_area_t area;

    lv_obj_get_coords(lv_event_get_current_target(event), &area);
    lv_draw_arc_dsc_init(&arc);
    arc.center = (lv_point_t){area.x1 + LIFE_DISPLAY_SIZE / 2, area.y1 + LIFE_DISPLAY_SIZE / 2};
    arc.color = life_text_color(app, own_seat(app));
    arc.radius = LIFE_DISPLAY_SIZE / 2;
    arc.width = 5;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);
    arc.radius = RING_RADIUS;
    arc.width = RING_WIDTH;
    for (int i = 0; i < RING_STEPS; i++) {
        int start = 135 + i * 270 / RING_STEPS;
        if (i == app->room.ring_lit) arc.color = lv_color_hex(AR_COLOR_TRACK);
        arc.start_angle = (start + 1) % 360;
        arc.end_angle = (start + 270 / RING_STEPS - 1) % 360;
        lv_draw_arc(layer, &arc);
    }
}

void life_mine_refresh_clock(life_app_t *app)
{
    char clock[12];
    char text[32];

    lv_obj_set_style_text_color(app->title, lv_color_hex(life_clock_show(app, clock, sizeof(clock))), 0);
    /* In a room each device counts from when it came. */
    if (life_in_room(app)) lv_snprintf(text, sizeof(text), "Vez %d", app->game.now.turn);
    else lv_snprintf(text, sizeof(text), "Vez %d • %s", app->game.now.turn, clock);
    life_set_text(app->title, text);
}

void life_mine_refresh(life_app_t *app)
{
    const life_state_t *now = &app->game.now;
    const life_room_t *room = &app->room;
    int seat = own_seat(app);
    int change = life_move_change(app, seat);
    life_outcome_t outcome = life_outcome(now, seat);
    bool own_turn = now->turn_player == seat;
    char text[32];

    life_set_number(app->life, now->life[seat]);
    lv_obj_set_style_text_color(app->life, lv_color_hex(outcome == LIFE_ALIVE ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
    int lit = LV_CLAMP(0, (now->life[seat] * RING_STEPS + now->start - 1) / now->start, RING_STEPS);
    if (lit != app->room.ring_lit) {
        app->room.ring_lit = lit;
        lv_obj_invalidate(app->room.ring);
    }
    lv_obj_set_style_text_color(app->note, lv_color_hex(change < 0 ? LIFE_LOSS : change > 0 ? LIFE_GAIN : AR_COLOR_TEXT), 0);
    if (room->role == LIFE_ROOM_GUEST && !room->was_joined) {
        life_show_words(app->note, "Reconectando...", &ar_font_16);
    } else if (change != 0) {
        lv_snprintf(text, sizeof(text), "%+d", change);
        life_show_words(app->note, text, &ar_font_32);
    } else if (app->begins_left_ms > 0) {
        if (now->first_player == seat) lv_snprintf(text, sizeof(text), life_in_room(app) ? "Você começa" : "Começa");
        else lv_snprintf(text, sizeof(text), "%s começa", life_seat_long(app, now->first_player));
        life_show_words(app->note, text, &ar_font_16);
    } else if (outcome != LIFE_ALIVE) {
        life_show_words(app->note, "Derrotado", &ar_font_16);
    } else if (life_winner(now) == seat) {
        life_show_words(app->note, "Venceu", &ar_font_16);
    } else {
        life_show_marks(app, app->note, seat, 2);
    }
    for (int i = 0; i < now->players; i++) {
        lv_obj_t *chip = room->chip[i];
        if (chip == NULL) continue;
        int other = life_move_change(app, i);
        bool out = life_outcome(now, i) != LIFE_ALIVE;
        lv_snprintf(text, sizeof(text), "%d", now->life[i]);
        life_set_text(lv_obj_get_child(chip, 0), text);
        /* A change takes the place of the name for a moment. */
        if (other != 0) lv_snprintf(text, sizeof(text), "%+d", other);
        else lv_snprintf(text, sizeof(text), "%.3s", life_seat_short(app, i));
        life_set_text(lv_obj_get_child(chip, 1), text);
        lv_obj_set_style_bg_color(chip, out ? lv_color_hex(AR_COLOR_TRACK) : lv_color_mix(life_seat_color(app, i), lv_color_black(), LV_OPA_80), 0);
        lv_obj_set_style_border_width(chip, now->turn_player == i ? 3 : 0, 0);
        lv_obj_set_style_opa(chip, !life_in_room(app) || is_there(app, i) ? LV_OPA_COVER : LV_OPA_50, 0);
    }
    life_set_text(lv_obj_get_child(room->pass, 0), app->paused ? "Seguir" : "Passar");
    life_set_text(lv_obj_get_child(room->pass, 1), app->paused ? AR_ICON_PLAY : AR_ICON_NEXT);
    lv_obj_set_style_bg_color(room->pass, lv_color_hex(own_turn ? LIFE_TURN : AR_COLOR_SURFACE), 0);
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_text_color(lv_obj_get_child(room->pass, i), lv_color_hex(own_turn ? AR_COLOR_TEXT : AR_COLOR_DISABLED), 0);
    }
    if (app->undo != NULL) lv_obj_set_style_text_color(app->undo, lv_color_hex(life_can_undo(&app->game) ? 0xFF9F40 : AR_COLOR_DISABLED), 0);
    life_mine_refresh_clock(app);
}

static void add_other(ar_app_context_t *context, lv_obj_t *box, int player, int angle)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *chip = ar_ui_circle(box, OTHER_SIZE, AR_COLOR_TRACK);

    lv_obj_set_style_border_color(chip, lv_color_white(), 0);
    lv_obj_set_clickable(chip, true);
    lv_obj_set_user_data(chip, (void *)(intptr_t)player);
    lv_obj_add_event_cb(chip, on_other, LV_EVENT_CLICKED, context);
    put_around(chip, angle);
    lv_obj_align(ar_ui_label(chip, "", &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -7);
    lv_obj_align(ar_ui_label(chip, "", &ar_font_16, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, 12);
    app->room.chip[player] = chip;
}

static lv_obj_t *add_button(ar_app_context_t *context, lv_obj_t *box, const char *icon, uint32_t color, int angle, lv_event_cb_t on_clicked)
{
    lv_obj_t *button = ar_ui_icon_button(box, icon, on_clicked, context);
    lv_obj_t *label = lv_obj_get_child(button, 0);

    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    put_around(button, angle);
    return label;
}

void life_mine_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    life_room_t *room = &app->room;
    int players = app->game.now.players;
    int seat = own_seat(app);

    room->ring = ar_ui_box(box, LIFE_DISPLAY_SIZE, LIFE_DISPLAY_SIZE);
    room->ring_lit = -1;
    lv_obj_add_event_cb(room->ring, on_draw_mine, LV_EVENT_DRAW_MAIN, context);
    memset(room->chip, 0, sizeof(room->chip));
    /* In the order they play after this one, over the ring. */
    for (int i = 1; i < players; i++) add_other(context, box, (seat + i) % players, 270 + (i * 2 - players) * 30);

    lv_obj_t *name = ar_ui_label(box, life_seat_short(app, seat), &ar_font_22, AR_COLOR_TEXT);
    lv_obj_set_style_text_color(name, life_text_color(app, seat), 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -58);
    app->life = ar_ui_label(box, "", &ar_font_72, AR_COLOR_TEXT);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, MINE_LIFE_Y);
    if (!life_in_room(app)) {
        lv_obj_set_clickable(app->life, true);
        lv_obj_add_event_cb(app->life, on_exact, LV_EVENT_CLICKED, context);
    }
    lv_obj_set_height(life_add_step(context, box, -1, -82, MINE_LIFE_Y, on_step), 90);
    lv_obj_set_height(life_add_step(context, box, 1, 82, MINE_LIFE_Y, on_step), 90);
    app->note = ar_ui_label(box, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_align(app->note, LV_ALIGN_CENTER, 0, 50);
    lv_obj_set_clickable(app->note, true);
    lv_obj_add_event_cb(app->note, on_marks, LV_EVENT_CLICKED, context);
    app->title = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, 88);

    add_button(context, box, AR_ICON_SKULL, 0x3DDC84, 168, on_counters);
    add_button(context, box, AR_ICON_LIST, AR_COLOR_TEXT, 130, on_menu);
    if (life_alone(app)) add_button(context, box, AR_ICON_PEOPLE, 0x4FC3F7, 12, life_edit_seat);
    else add_button(context, box, AR_ICON_TARGET, 0xFF6B6B, 12, on_attack);
    /* Only who keeps the game can undo. */
    app->undo = room->role == LIFE_ROOM_GUEST ? NULL : add_button(context, box, AR_ICON_UNDO, AR_COLOR_DISABLED, 50, life_undo_here);
    room->pass = ar_ui_pill(box, 122, "Passar", on_pass, context);
    lv_obj_align(room->pass, LV_ALIGN_CENTER, 0, 140);
    lv_obj_align(lv_obj_get_child(room->pass, 0), LV_ALIGN_CENTER, -10, 0);
    lv_obj_align(ar_ui_label(room->pass, AR_ICON_NEXT, &ar_icons_16, AR_COLOR_TEXT), LV_ALIGN_CENTER, 34, 0);
}
