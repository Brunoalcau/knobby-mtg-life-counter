#include "life_app.h"

#include <string.h>

/* Name, colour and deck of each player. They stay from one game to the next,
 * only in this device. */

#define KEY_SEATS "seats"
#define KEY_SEAT_DECKS "seatdecks"

_Static_assert(sizeof(life_deck_t) <= AR_APP_DATA_MAX, "a deck must fit in one key");

/* ---------- storage ---------- */

/* What the keyboard here can type. */
bool life_text_valid(const char *text, size_t size)
{
    if (memchr(text, '\0', size) == NULL) return false;
    for (; *text != '\0'; text++) {
        if (*text != ' ' && (*text < 'A' || *text > 'Z')) return false;
    }
    return true;
}

bool life_seats_valid(const life_seats_t *seats)
{
    if (seats->version != LIFE_SEATS_VERSION) return false;
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (seats->color[i] >= LIFE_COLOR_COUNT || !life_text_valid(seats->name[i], sizeof(seats->name[i]))) return false;
        for (int other = 0; other < i; other++) {
            if (seats->color[i] == seats->color[other]) return false;
        }
    }
    return true;
}

static bool deck_valid(const life_deck_t *deck)
{
    return deck->version == LIFE_DECK_VERSION && life_text_valid(deck->name, sizeof(deck->name)) &&
           life_text_valid(deck->commander, sizeof(deck->commander)) && life_text_valid(deck->partner, sizeof(deck->partner));
}

static void deck_key(int deck, char key[8])
{
    lv_snprintf(key, 8, "deck%d", deck);
}

void life_seats_save(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);

    ar_app_save_data(context, KEY_SEATS, &app->seats, sizeof(app->seats));
    ar_app_save_data(context, KEY_SEAT_DECKS, app->seat_deck, sizeof(app->seat_deck));
    life_seat_people_save(context);
}

static void save_deck(ar_app_context_t *context, int deck)
{
    const life_app_t *app = ar_app_data(context);
    char key[8];

    deck_key(deck, key);
    ar_app_save_data(context, key, &app->decks[deck], sizeof(app->decks[deck]));
}

void life_seats_load(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_seats_t *seats = &app->seats;

    if (ar_app_load_data(context, KEY_SEATS, seats, sizeof(*seats)) != sizeof(*seats) || !life_seats_valid(seats)) {
        memset(seats, 0, sizeof(*seats));
        seats->version = LIFE_SEATS_VERSION;
        for (int i = 0; i < LIFE_PLAYERS_MAX; i++) seats->color[i] = (uint8_t)i;
    }
    for (int i = 0; i < LIFE_DECKS_MAX; i++) {
        life_deck_t *deck = &app->decks[i];
        char key[8];
        deck_key(i, key);
        if (ar_app_load_data(context, key, deck, sizeof(*deck)) != sizeof(*deck) || !deck_valid(deck)) memset(deck, 0, sizeof(*deck));
    }
    if (ar_app_load_data(context, KEY_SEAT_DECKS, app->seat_deck, sizeof(app->seat_deck)) != sizeof(app->seat_deck)) {
        memset(app->seat_deck, 0, sizeof(app->seat_deck));
    }
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        int deck = app->seat_deck[i];
        if (deck > LIFE_DECKS_MAX || (deck > 0 && app->decks[deck - 1].version == 0)) app->seat_deck[i] = 0;
    }
    life_people_load(context);
}

/* ---------- decks ---------- */

const char *life_deck_title(const life_deck_t *deck)
{
    if (deck->name[0] != '\0') return deck->name;
    return deck->commander[0] != '\0' ? deck->commander : "Sem nome";
}

const char *life_deck_of(const life_app_t *app, int player)
{
    int deck = app->seat_deck[player];
    return deck > 0 ? life_deck_title(&app->decks[deck - 1]) : NULL;
}

const char *life_commander_of(const life_app_t *app, int player)
{
    int deck = app->seat_deck[player];
    return deck > 0 && app->decks[deck - 1].commander[0] != '\0' ? app->decks[deck - 1].commander : NULL;
}

static void on_seat_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->seat_back);
}
static void on_seat(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_SEAT); }
static void on_decks(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_DECKS); }

static void erase_deck(ar_app_context_t *context, int deck)
{
    life_app_t *app = ar_app_data(context);

    memset(&app->decks[deck], 0, sizeof(app->decks[deck]));
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (app->seat_deck[i] == deck + 1) app->seat_deck[i] = 0;
    }
    save_deck(context, deck);
    life_seats_save(context);
    life_people_forget_deck(context, deck);
}

/* A deck left with nothing written is not kept. */
static void on_deck_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    const life_deck_t *deck = &app->decks[app->deck];

    if (deck->version != 0 && deck->name[0] == '\0' && deck->commander[0] == '\0' && deck->partner[0] == '\0') erase_deck(context, app->deck);
    life_open_page(context, PAGE_DECKS);
}

static void on_choose_deck(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->seat_deck[app->player] = (uint8_t)life_index_of(event);
    life_seats_save(context);
    life_person_keep(context, app->player);
    life_open_page(context, PAGE_SEAT);
}

static void on_edit_deck(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->deck = life_index_of(event);
    life_open_page(context, PAGE_DECK);
}

/* One tap must not lose a deck. */
static void on_erase_deck(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (!app->erase_armed) {
        app->erase_armed = true;
        lv_label_set_text(lv_obj_get_child(lv_event_get_current_target(event), 0), "Apagar?");
        return;
    }
    erase_deck(context, app->deck);
    life_open_page(context, PAGE_DECKS);
}

lv_obj_t *life_add_choice_row(ar_app_context_t *context, const char *text, int value, bool chosen, lv_event_cb_t on_clicked)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *row = ar_ui_list_row(app->list, on_clicked, context);
    lv_obj_t *label = ar_ui_label(row, text, &ar_font_16, AR_COLOR_TEXT);

    lv_obj_set_user_data(row, (void *)(intptr_t)value);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_size(label, 150, 20);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 48, 0);
    if (chosen) lv_obj_align(ar_ui_label(row, AR_ICON_CHECK, &ar_icons_24, AR_COLOR_GREEN), LV_ALIGN_LEFT_MID, 16, 0);
    return row;
}

void life_decks_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    int chosen = app->seat_deck[app->player];
    int free_deck = LIFE_NOBODY;

    life_start_list(app, box, "Deck");
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    life_add_choice_row(context, "Nenhum", 0, chosen == 0, on_choose_deck);
    for (int i = 0; i < LIFE_DECKS_MAX; i++) {
        if (app->decks[i].version == 0) {
            if (free_deck == LIFE_NOBODY) free_deck = i;
            continue;
        }
        lv_obj_t *row = life_add_choice_row(context, life_deck_title(&app->decks[i]), i + 1, chosen == i + 1, on_choose_deck);
        lv_obj_t *edit = ar_ui_icon_button(row, AR_ICON_SETTINGS, on_edit_deck, context);
        lv_obj_set_user_data(edit, (void *)(intptr_t)i);
        lv_obj_align(edit, LV_ALIGN_RIGHT_MID, -2, 0);
    }
    if (free_deck != LIFE_NOBODY) life_add_choice_row(context, "Novo deck", free_deck, false, on_edit_deck);
    life_add_done(context, box, "Pronto", on_seat);
}

/* ---------- typing ---------- */

void life_open_text(ar_app_context_t *context, char *text, int most, const char *hint)
{
    life_app_t *app = ar_app_data(context);

    app->text = text;
    app->text_max = most;
    app->text_hint = hint;
    app->text_back = app->page;
    life_open_page(context, PAGE_TEXT);
}

static void on_people(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_PEOPLE); }

static void on_deck_field(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    life_deck_t *deck = &app->decks[app->deck];

    switch (life_index_of(event)) {
    case 0: life_open_text(context, deck->name, LIFE_DECK_NAME_MAX, "Nome do deck"); break;
    case 1: life_open_text(context, deck->commander, LIFE_COMMANDER_NAME_MAX, "Comandante"); break;
    default: life_open_text(context, deck->partner, LIFE_COMMANDER_NAME_MAX, "Parceiro"); break;
    }
}

void life_deck_build(ar_app_context_t *context, lv_obj_t *box)
{
    static const char *const names[] = {"Nome", "Comandante", "Parceiro"};
    life_app_t *app = ar_app_data(context);
    const life_deck_t *deck = &app->decks[app->deck];
    const char *const values[] = {deck->name, deck->commander, deck->partner};

    app->erase_armed = false;
    life_start_list(app, box, deck->version == 0 ? "Novo deck" : "Editar deck");
    for (int i = 0; i < 3; i++) {
        lv_obj_t *row = ar_ui_list_row(app->list, on_deck_field, context);
        bool written = values[i][0] != '\0';
        lv_obj_set_user_data(row, (void *)(intptr_t)i);
        lv_obj_set_height(row, 60);
        lv_obj_align(ar_ui_label(row, names[i], &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_TOP_MID, 0, 8);
        lv_obj_t *value = ar_ui_label(row, written ? values[i] : "Toque para escrever", &ar_font_16, written ? AR_COLOR_TEXT : AR_COLOR_DISABLED);
        lv_label_set_long_mode(value, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(value, 224, 20);
        lv_obj_align(value, LV_ALIGN_BOTTOM_MID, 0, -8);
    }
    if (deck->version == 0) life_add_done(context, box, "Voltar", on_decks);
    else life_add_bottom(context, box, "Apagar", on_erase_deck, "Pronto", on_deck_done);
}

/* The key 26 is the space, 27 erases the last letter. */
#define KEY_SPACE 26
#define KEY_ERASE 27
#define KEYS (KEY_ERASE + 1)

static void on_letter(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    int length = (int)strlen(app->text);
    int key = life_index_of(event);

    if (key == KEY_ERASE) {
        if (length == 0) return;
        app->text[length - 1] = '\0';
    } else {
        if (length >= app->text_max || (key == KEY_SPACE && length == 0)) return;
        app->text[length] = key == KEY_SPACE ? ' ' : (char)('A' + key);
        app->text[length + 1] = '\0';
    }
    if (app->text_back == PAGE_DECK) {
        life_deck_t *deck = &app->decks[app->deck];
        bool is_new = deck->version == 0;
        /* Whoever writes a new deck is going to use it. */
        if (is_new) app->seat_deck[app->player] = (uint8_t)(app->deck + 1);
        deck->version = LIFE_DECK_VERSION;
        save_deck(context, app->deck);
        life_seats_save(context);
        if (is_new) life_person_keep(context, app->player);
    } else {
        life_person_typed(context);
    }
    life_text_refresh(app);
}

static void on_text_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->text_back == PAGE_DECK ? PAGE_DECK : life_person_named(context));
}

/* A person may be edited without sitting at the table. */
static lv_color_t text_color(const life_app_t *app)
{
    return app->text_back == PAGE_PERSON ? life_color_on_black(app->people.one[app->person].color) : life_text_color(app, app->player);
}

void life_text_refresh(life_app_t *app)
{
    bool written = app->text[0] != '\0';

    life_set_text(app->title, written ? app->text : app->text_hint);
    lv_obj_set_style_text_font(app->title, strlen(app->text) > 10 ? &ar_font_16 : &ar_font_22, 0);
    lv_obj_set_style_text_color(app->title, written ? text_color(app) : lv_color_hex(AR_COLOR_DISABLED), 0);
}

void life_text_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *keys = ar_ui_box(box, 7 * 40 + 6 * 3, 4 * AR_TOUCH_MIN + 3 * 3);

    app->title = ar_ui_title(box, "");
    lv_obj_align(keys, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_flex_flow(keys, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(keys, 3, 0);
    lv_obj_set_style_pad_row(keys, 3, 0);
    for (int i = 0; i < KEYS; i++) {
        char letter[2] = {(char)('A' + i), '\0'};
        lv_obj_t *key = ar_ui_pill(keys, 40, i < KEY_SPACE ? letter : i == KEY_SPACE ? "esp" : AR_ICON_BACKSPACE, on_letter, context);
        lv_obj_set_user_data(key, (void *)(intptr_t)i);
        lv_obj_set_style_radius(key, 10, 0);
        if (i == KEY_ERASE) lv_obj_set_style_text_font(lv_obj_get_child(key, 0), &ar_icons_16, 0);
    }
    life_add_done(context, box, "Pronto", on_text_done);
}

/* ---------- colour ---------- */

void life_take_color(life_app_t *app, int player, int color)
{
    uint8_t *colors = app->seats.color;

    /* Whoever had it gets the old one, so that two players never look the same. */
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (colors[i] == color) colors[i] = colors[player];
    }
    colors[player] = (uint8_t)color;
}

void life_set_color(ar_app_context_t *context, int color)
{
    life_app_t *app = ar_app_data(context);

    life_take_color(app, app->player, color);
    life_seats_save(context);
    life_person_keep(context, app->player);
    life_seat_refresh(app);
}

static void on_color(lv_event_t *event)
{
    life_set_color(lv_event_get_user_data(event), life_index_of(event));
}

void life_seat_refresh(life_app_t *app)
{
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    for (int i = 0; i < LIFE_COLOR_COUNT; i++) {
        lv_obj_set_style_border_width(app->swatch[i], i == app->seats.color[app->player] ? 4 : 0, 0);
    }
}

void life_seat_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *colors = ar_ui_box(box, 6 * AR_TOUCH_MIN + 5 * 4, 3 * AR_TOUCH_MIN + 2 * 8);

    app->title = ar_ui_title(box, life_seat_long(app, app->player));
    lv_obj_align(app->title, LV_ALIGN_TOP_MID, 0, 32);
    lv_obj_align(ar_ui_pill(box, 112, "Jogador", on_people, context), LV_ALIGN_TOP_MID, -60, 72);
    lv_obj_align(ar_ui_pill(box, 112, "Deck", on_decks, context), LV_ALIGN_TOP_MID, 60, 72);
    lv_obj_align(colors, LV_ALIGN_TOP_MID, 0, 128);
    lv_obj_set_flex_flow(colors, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(colors, 4, 0);
    lv_obj_set_style_pad_row(colors, 8, 0);
    for (int i = 0; i < LIFE_COLOR_COUNT; i++) {
        lv_obj_t *swatch = ar_ui_circle(colors, AR_TOUCH_MIN, life_palette[i]);
        lv_obj_set_clickable(swatch, true);
        lv_obj_set_user_data(swatch, (void *)(intptr_t)i);
        lv_obj_set_style_border_color(swatch, lv_color_white(), 0);
        lv_obj_add_event_cb(swatch, on_color, LV_EVENT_CLICKED, context);
        app->swatch[i] = swatch;
    }
    life_add_done(context, box, "Pronto", on_seat_done);
}
