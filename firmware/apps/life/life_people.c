#include "life_app.h"

#include <string.h>

/* Who plays often: name, colour, last deck and results. A name is personal
 * data: it is optional, stays in this device, is never logged or sent, and
 * erasing someone also takes the name out of the last games. */

#define KEY_PEOPLE "people"
#define KEY_SEAT_PEOPLE "seatpeople"
#define KEY_DECK_TALLY "decktally"
#define PEOPLE_VERSION 1

_Static_assert(sizeof(life_people_t) == 218 && sizeof(life_people_t) <= AR_APP_DATA_MAX, "everyone in one key");

/* ---------- storage ---------- */

static void save_people(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);

    /* What was counted before can no longer be put back as it was. */
    app->counted.id = 0;
    ar_app_save_data(context, KEY_PEOPLE, &app->people, sizeof(app->people));
}

static void save_tally(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);

    ar_app_save_data(context, KEY_DECK_TALLY, app->deck_tally, sizeof(app->deck_tally));
}

void life_seat_people_save(ar_app_context_t *context)
{
    const life_app_t *app = ar_app_data(context);

    ar_app_save_data(context, KEY_SEAT_PEOPLE, app->seat_person, sizeof(app->seat_person));
}

static bool person_valid(const life_person_t *person)
{
    return life_text_valid(person->name, sizeof(person->name)) && person->color < LIFE_COLOR_COUNT &&
           person->deck <= LIFE_DECKS_MAX && person->wins <= person->games && person->streak <= person->best_streak;
}

static int find_name(const life_app_t *app, const char *name, int except)
{
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        if (i != except && name[0] != '\0' && strcmp(app->people.one[i].name, name) == 0) return i;
    }
    return LIFE_NOBODY;
}

static int free_place(const life_app_t *app)
{
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        if (app->people.one[i].name[0] == '\0') return i;
    }
    return LIFE_NOBODY;
}

/* The colour and the deck of a seat are what its person will find next time. */
static void copy_look(life_app_t *app, int player)
{
    life_person_t *person = &app->people.one[app->seat_person[player] - 1];

    person->color = app->seats.color[player];
    person->deck = app->seat_deck[player];
}

void life_people_load(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_people_t *people = &app->people;

    if (ar_app_load_data(context, KEY_PEOPLE, people, sizeof(*people)) != sizeof(*people) || people->version != PEOPLE_VERSION) {
        memset(people, 0, sizeof(*people));
        people->version = PEOPLE_VERSION;
    }
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        life_person_t *person = &people->one[i];
        if (!person_valid(person) || person->name[0] == '\0') memset(person, 0, sizeof(*person));
        else if (person->deck > 0 && app->decks[person->deck - 1].version == 0) person->deck = 0;
    }
    if (ar_app_load_data(context, KEY_DECK_TALLY, app->deck_tally, sizeof(app->deck_tally)) != sizeof(app->deck_tally)) {
        memset(app->deck_tally, 0, sizeof(app->deck_tally));
    }
    if (ar_app_load_data(context, KEY_SEAT_PEOPLE, app->seat_person, sizeof(app->seat_person)) != sizeof(app->seat_person)) {
        /* Before 0.12 a name belonged only to its seat. */
        memset(app->seat_person, 0, sizeof(app->seat_person));
        for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
            int place = free_place(app);
            if (app->seats.name[i][0] == '\0' || place == LIFE_NOBODY || find_name(app, app->seats.name[i], LIFE_NOBODY) != LIFE_NOBODY) continue;
            memcpy(people->one[place].name, app->seats.name[i], sizeof(people->one[place].name));
            app->seat_person[i] = (uint8_t)(place + 1);
            copy_look(app, i);
        }
        save_people(context);
        life_seat_people_save(context);
    }
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        int person = app->seat_person[i];
        bool known = person > 0 && person <= LIFE_PEOPLE_MAX && people->one[person - 1].name[0] != '\0';
        for (int other = 0; other < i; other++) known &= app->seat_person[other] != person;
        if (!known) app->seat_person[i] = 0;
        else memcpy(app->seats.name[i], people->one[person - 1].name, sizeof(app->seats.name[i]));
    }
}

/* ---------- who sits where ---------- */

void life_person_keep(ar_app_context_t *context, int player)
{
    life_app_t *app = ar_app_data(context);

    if (app->seat_person[player] == 0) return;
    copy_look(app, player);
    save_people(context);
}

static int seat_of(const life_app_t *app, int person)
{
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) {
        if (app->seat_person[i] == person + 1) return i;
    }
    return LIFE_NOBODY;
}

static void swap_seats(life_app_t *app, int a, int b)
{
    char name[LIFE_NAME_MAX + 1];
    uint8_t color = app->seats.color[a], deck = app->seat_deck[a], person = app->seat_person[a];

    memcpy(name, app->seats.name[a], sizeof(name));
    memcpy(app->seats.name[a], app->seats.name[b], sizeof(name));
    memcpy(app->seats.name[b], name, sizeof(name));
    app->seats.color[a] = app->seats.color[b];
    app->seat_deck[a] = app->seat_deck[b];
    app->seat_person[a] = app->seat_person[b];
    app->seats.color[b] = color;
    app->seat_deck[b] = deck;
    app->seat_person[b] = person;
}

static void sit(ar_app_context_t *context, int player, int person)
{
    life_app_t *app = ar_app_data(context);
    int before = person == LIFE_NOBODY ? LIFE_NOBODY : seat_of(app, person);

    if (person == LIFE_NOBODY) {
        app->seat_person[player] = 0;
        app->seat_deck[player] = 0;
        memset(app->seats.name[player], 0, sizeof(app->seats.name[player]));
    } else if (before != LIFE_NOBODY) {
        if (before != player) swap_seats(app, before, player);
    } else {
        const life_person_t *who = &app->people.one[person];
        bool taken = false;
        for (int i = 0; i < LIFE_PLAYERS_MAX; i++) taken |= i != player && app->seat_person[i] != 0 && app->seats.color[i] == who->color;
        memcpy(app->seats.name[player], who->name, sizeof(app->seats.name[player]));
        app->seat_person[player] = (uint8_t)(person + 1);
        app->seat_deck[player] = who->deck;
        /* Someone saved who already sits here keeps the colour. */
        if (!taken) life_take_color(app, player, who->color);
    }
    life_seats_save(context);
}

static void forget(ar_app_context_t *context, int person, const char *name)
{
    life_app_t *app = ar_app_data(context);
    life_person_t *who = &app->people.one[person];
    int player = seat_of(app, person);

    if (player != LIFE_NOBODY) sit(context, player, LIFE_NOBODY);
    if (name[0] != '\0') life_records_forget(context, name);
    memset(who, 0, sizeof(*who));
    save_people(context);
}

void life_people_forget_deck(ar_app_context_t *context, int deck)
{
    life_app_t *app = ar_app_data(context);

    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        if (app->people.one[i].deck == deck + 1) app->people.one[i].deck = 0;
    }
    memset(&app->deck_tally[deck], 0, sizeof(app->deck_tally[deck]));
    save_people(context);
    save_tally(context);
}

/* ---------- results ---------- */

static void count_one(uint16_t *games, uint16_t *wins, bool won)
{
    if (*games == UINT16_MAX) return;
    ++*games;
    *wins = (uint16_t)(*wins + won);
}

void life_people_count(ar_app_context_t *context, int winner)
{
    life_app_t *app = ar_app_data(context);

    for (int i = 0; i < app->game.now.players; i++) {
        bool won = winner == i + 1;
        if (app->seat_deck[i] > 0) {
            life_tally_t *deck = &app->deck_tally[app->seat_deck[i] - 1];
            count_one(&deck->games, &deck->wins, won);
        }
        if (app->seat_person[i] == 0) continue;
        life_person_t *person = &app->people.one[app->seat_person[i] - 1];
        count_one(&person->games, &person->wins, won);
        person->streak = won ? (uint8_t)LV_MIN(person->streak + 1, UINT8_MAX) : 0;
        person->best_streak = LV_MAX(person->best_streak, person->streak);
    }
    save_people(context);
    save_tally(context);
}

/* ---------- the list, to choose who sits here ---------- */

static void on_seat(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_SEAT); }

static void on_choose_person(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);

    sit(context, app->player, life_index_of(event) - 1);
    life_open_page(context, PAGE_SEAT);
}

static void open_person(lv_event_t *event, life_page_t back)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->person = life_index_of(event);
    app->person_back = back;
    life_open_page(context, PAGE_PERSON);
}

static void on_edit_person(lv_event_t *event) { open_person(event, PAGE_PEOPLE); }
static void on_scored_person(lv_event_t *event) { open_person(event, PAGE_SCORES); }

static void on_new_person(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->person = life_index_of(event);
    memset(&app->people.one[app->person], 0, sizeof(app->people.one[0]));
    life_open_text(context, app->people.one[app->person].name, LIFE_NAME_MAX, "Nome");
}

void life_people_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    int chosen = app->seat_person[app->player];
    int place = free_place(app);

    life_start_list(app, box, "Jogador");
    lv_obj_set_style_text_color(app->title, life_text_color(app, app->player), 0);
    life_add_choice_row(context, "Nenhum", 0, chosen == 0, on_choose_person);
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        if (app->people.one[i].name[0] == '\0') continue;
        lv_obj_t *row = life_add_choice_row(context, app->people.one[i].name, i + 1, chosen == i + 1, on_choose_person);
        lv_obj_t *edit = ar_ui_icon_button(row, AR_ICON_SETTINGS, on_edit_person, context);
        lv_obj_set_user_data(edit, (void *)(intptr_t)i);
        lv_obj_align(edit, LV_ALIGN_RIGHT_MID, -2, 0);
    }
    if (place != LIFE_NOBODY) life_add_choice_row(context, "Novo jogador", place, false, on_new_person);
    lv_obj_t *note = ar_ui_list_row(app->list, NULL, NULL);
    lv_obj_set_style_bg_opa(note, LV_OPA_TRANSP, 0);
    lv_obj_center(ar_ui_label(note, "Ficam só neste aparelho", &ar_font_16, AR_COLOR_MUTED));
    life_add_done(context, box, "Pronto", on_seat);
}

/* ---------- a name being typed ---------- */

void life_person_typed(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    int player = seat_of(app, app->person);

    /* Whoever writes a new name is going to sit here. */
    if (player == LIFE_NOBODY && app->text_back == PAGE_PEOPLE) {
        player = app->player;
        app->seat_person[player] = (uint8_t)(app->person + 1);
        copy_look(app, player);
    }
    if (player != LIFE_NOBODY) {
        memcpy(app->seats.name[player], app->people.one[app->person].name, sizeof(app->seats.name[player]));
        life_seats_save(context);
    }
    save_people(context);
}

life_page_t life_person_named(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    bool is_new = app->text_back == PAGE_PEOPLE;
    const char *name = app->people.one[app->person].name;
    int same = is_new ? find_name(app, name, app->person) : LIFE_NOBODY;

    if (same != LIFE_NOBODY) {
        /* It is someone already saved, with the results so far. */
        sit(context, app->player, LIFE_NOBODY);
        memset(&app->people.one[app->person], 0, sizeof(app->people.one[0]));
        save_people(context);
        sit(context, app->player, same);
    } else if (name[0] == '\0') {
        forget(context, app->person, is_new ? "" : app->person_name);
        if (!is_new) return app->person_back;
    }
    return is_new ? PAGE_SEAT : PAGE_PERSON;
}

/* ---------- one person ---------- */

static void on_person_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->person_back);
}

static void on_rename(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);
    char *name = app->people.one[app->person].name;

    memcpy(app->person_name, name, sizeof(app->person_name));
    life_open_text(context, name, LIFE_NAME_MAX, "Nome");
}

/* The first tap only asks. */
static bool armed(lv_event_t *event, const char *question)
{
    life_app_t *app = ar_app_data(lv_event_get_user_data(event));

    if (app->erase_armed) return true;
    app->erase_armed = true;
    lv_label_set_text(lv_obj_get_child(lv_event_get_current_target(event), 0), question);
    return false;
}

static void on_erase_person(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);

    if (!armed(event, "Apagar?")) return;
    forget(context, app->person, app->people.one[app->person].name);
    life_open_page(context, app->person_back);
}

void life_person_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_person_t *person = &app->people.one[app->person];
    lv_color_t color = life_color_on_black(person->color);

    app->erase_armed = false;
    app->arc = ar_ui_edge_arc(box, 0, LV_MAX(person->games, 1), 0);
    lv_obj_set_style_arc_color(app->arc, color, LV_PART_INDICATOR);
    lv_arc_set_value(app->arc, person->wins);
    app->title = ar_ui_title(box, person->name);
    lv_obj_set_style_text_color(app->title, color, 0);
    app->life = ar_ui_label(box, "", &ar_font_72, AR_COLOR_TEXT);
    life_set_number(app->life, person->wins);
    lv_obj_align(app->life, LV_ALIGN_CENTER, 0, -48);
    app->note = ar_ui_label(box, "Nenhuma partida ainda", &ar_font_16, AR_COLOR_TEXT);
    if (person->games > 0) {
        lv_label_set_text_fmt(app->note, "%s em %d %s", person->wins == 1 ? "vitória" : "vitórias", person->games,
                              person->games == 1 ? "partida" : "partidas");
        lv_obj_align(ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 30);
        lv_label_set_text_fmt(lv_obj_get_child(box, -1), "%d%% • seguidas: %d • recorde: %d", (person->wins * 100 + person->games / 2) / person->games,
                              person->streak, person->best_streak);
    }
    lv_obj_align(app->note, LV_ALIGN_CENTER, 0, 6);
    lv_obj_align(ar_ui_pill(box, 112, "Nome", on_rename, context), LV_ALIGN_CENTER, 0, 74);
    life_add_bottom(context, box, "Apagar", on_erase_person, "Pronto", on_person_done);
}

/* ---------- everyone ---------- */

static void on_menu(lv_event_t *event) { life_open_page(lv_event_get_user_data(event), PAGE_MENU); }

static void on_reset(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    if (!armed(event, "Zerar?")) return;
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        life_person_t *person = &app->people.one[i];
        person->games = person->wins = 0;
        person->streak = person->best_streak = 0;
    }
    memset(app->deck_tally, 0, sizeof(app->deck_tally));
    save_people(context);
    save_tally(context);
    life_open_page(context, PAGE_SCORES);
}

static lv_obj_t *add_score(ar_app_context_t *context, const char *name, lv_color_t color, int wins, int games, lv_event_cb_t on_clicked)
{
    life_app_t *app = ar_app_data(context);
    lv_obj_t *row = ar_ui_list_row(app->list, on_clicked, context);
    lv_obj_t *label = ar_ui_label(row, name, &ar_font_16, 0);
    lv_obj_t *score = ar_ui_label(row, "", &ar_font_16, AR_COLOR_TEXT);

    lv_obj_set_style_text_color(label, color, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_size(label, 134, 20);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 18, 0);
    lv_label_set_text_fmt(score, "%d de %d", wins, games);
    lv_obj_align(score, LV_ALIGN_RIGHT_MID, -18, 0);
    return row;
}

/* More wins first; with the same, who needed fewer games. */
static bool ahead(int wins, int games, int other_wins, int other_games)
{
    return wins != other_wins ? wins > other_wins : games < other_games;
}

void life_scores_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    int order[LIFE_PEOPLE_MAX];
    int count = 0;
    bool any = false;

    app->erase_armed = false;
    for (int i = 0; i < LIFE_PEOPLE_MAX; i++) {
        const life_person_t *person = &app->people.one[i];
        int place = count;
        if (person->name[0] == '\0') continue;
        for (; place > 0; place--) {
            const life_person_t *other = &app->people.one[order[place - 1]];
            if (!ahead(person->wins, person->games, other->wins, other->games)) break;
            order[place] = order[place - 1];
        }
        order[place] = i;
        count++;
        any |= person->games > 0;
    }
    life_start_list(app, box, "Placar");
    for (int i = 0; i < count; i++) {
        const life_person_t *person = &app->people.one[order[i]];
        lv_obj_t *row = add_score(context, person->name, life_color_on_black(person->color), person->wins, person->games, on_scored_person);
        lv_obj_set_user_data(row, (void *)(intptr_t)order[i]);
    }
    for (int i = 0; i < LIFE_DECKS_MAX; i++) {
        const life_tally_t *deck = &app->deck_tally[i];
        if (app->decks[i].version == 0 || deck->games == 0) continue;
        any = true;
        add_score(context, life_deck_title(&app->decks[i]), lv_color_hex(AR_COLOR_MUTED), deck->wins, deck->games, NULL);
    }
    if (count == 0 && !any) {
        lv_obj_t *none = ar_ui_label(box, "Nenhum jogador salvo.\nSegure um jogador na mesa\ne toque em Editar.", &ar_font_16, AR_COLOR_MUTED);
        lv_obj_set_style_text_align(none, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(none);
    }
    if (any) life_add_bottom(context, box, "Zerar", on_reset, "Pronto", on_menu);
    else life_add_done(context, box, "Pronto", on_menu);
}
