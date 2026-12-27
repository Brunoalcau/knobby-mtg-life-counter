#include "app_air.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Two air conditioners already in Home Assistant. The app asks the house
 * server; it never talks to the appliances. Names stay short on the round
 * screen. The token is typed here, kept in storage and never shown in full. */

#define UNIT_COUNT 2
#define POLL_MS 400
#define KEY_URL "url"
#define KEY_TOKEN "token"
#define URL_MAX (AR_APP_HTTP_URL_MAX - 1)
#define TOKEN_MAX (AR_APP_HTTP_AUTH_MAX - 1)
#define TEMP_MIN_DEFAULT 16
#define TEMP_MAX_DEFAULT 30

typedef enum { PAGE_SETUP, PAGE_TYPE, PAGE_OFFLINE, PAGE_LIST, PAGE_UNIT } page_t;
typedef enum { TYPE_URL, TYPE_TOKEN } type_field_t;
typedef enum { JOB_NONE, JOB_PING, JOB_GET, JOB_COMMAND } job_t;

typedef struct {
    const char *label;
    const char *entity;
} unit_info_t;

static const unit_info_t units[UNIT_COUNT] = {
    {"Philco", "climate.ar_condicionado_philco_smart"},
    {"Quarto", "climate.ar_quarto"},
};

typedef struct {
    char state[16];
    int current;
    int target;
    int minimum;
    int maximum;
    bool known;
} unit_state_t;

typedef struct {
    page_t page;
    type_field_t typing;
    job_t job;
    int unit;
    int poll;
    int set;
    int key_focus;
    char url[URL_MAX + 1];
    char token[TOKEN_MAX + 1];
    char draft[TOKEN_MAX + 1];
    unit_state_t climate[UNIT_COUNT];
    char pending_path[64];
    char pending_body[AR_APP_HTTP_BODY_MAX];
    lv_obj_t *setup;
    lv_obj_t *type;
    lv_obj_t *offline;
    lv_obj_t *list;
    lv_obj_t *detail;
    lv_obj_t *url_value;
    lv_obj_t *token_value;
    lv_obj_t *draft_label;
    lv_obj_t *keys_box;
    lv_obj_t *rows[UNIT_COUNT];
    lv_obj_t *row_state[UNIT_COUNT];
    lv_obj_t *title;
    lv_obj_t *mode;
    lv_obj_t *temp;
    lv_obj_t *now;
    lv_obj_t *power;
    lv_obj_t *status;
    ar_app_context_t *context;
    bool command_waiting;
} air_t;

static const char *const sets[] = {
    "abcdefghijklmnopqrstuvwxyz",
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    "0123456789",
    ":/.+-_",
};
static const char *const set_names[] = {"abc", "ABC", "123", "+"};
#define SET_COUNT 4

static void show_page(air_t *app, page_t page);
static void refresh(air_t *app);
static bool begin_job(ar_app_context_t *context, job_t job);

static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static void wipe(char *text, size_t size)
{
    volatile char *byte = text;
    while (size-- > 0) *byte++ = '\0';
}

static bool json_string(const char *json, const char *key, char *out, size_t size)
{
    char pattern[24];
    const char *found;
    const char *start;
    const char *end;
    size_t length;

    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    found = strstr(json, pattern);
    if (found == NULL) return false;
    start = strchr(found + strlen(pattern), ':');
    if (start == NULL) return false;
    start = strchr(start, '"');
    if (start == NULL) return false;
    start++;
    end = strchr(start, '"');
    if (end == NULL) return false;
    length = (size_t)(end - start);
    if (length == 0 || length >= size) return false;
    memcpy(out, start, length);
    out[length] = '\0';
    return true;
}

static bool json_number(const char *json, const char *key, int *out)
{
    char pattern[32];
    const char *found;
    const char *start;

    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    found = strstr(json, pattern);
    if (found == NULL) return false;
    start = strchr(found + strlen(pattern), ':');
    if (start == NULL) return false;
    *out = atoi(start + 1);
    return true;
}

static const char *mode_name(const char *state)
{
    if (strcmp(state, "off") == 0) return "Desligado";
    if (strcmp(state, "cool") == 0) return "Gelo";
    if (strcmp(state, "heat") == 0) return "Quente";
    if (strcmp(state, "dry") == 0) return "Seco";
    if (strcmp(state, "fan_only") == 0) return "Ventilar";
    if (strcmp(state, "auto") == 0) return "Auto";
    if (strcmp(state, "unavailable") == 0) return "Sem resposta";
    return "Ligado";
}

static void load_login(ar_app_context_t *context, air_t *app)
{
    size_t size;

    size = ar_app_load_data(context, KEY_URL, app->url, sizeof(app->url) - 1);
    app->url[size] = '\0';
    size = ar_app_load_data(context, KEY_TOKEN, app->token, sizeof(app->token) - 1);
    app->token[size] = '\0';
}

static bool save_login(ar_app_context_t *context, air_t *app)
{
    return ar_app_save_data(context, KEY_URL, app->url, strlen(app->url)) &&
           ar_app_save_data(context, KEY_TOKEN, app->token, strlen(app->token));
}

static bool login_ready(const air_t *app)
{
    return app->url[0] != '\0' && app->token[0] != '\0';
}

static void make_url(const air_t *app, const char *path, char *url, size_t size)
{
    size_t length = strlen(app->url);

    while (length > 0 && app->url[length - 1] == '/') length--;
    snprintf(url, size, "%.*s%s", (int)length, app->url, path);
}

static void hide_all(air_t *app)
{
    lv_obj_set_hidden(app->setup, true);
    lv_obj_set_hidden(app->type, true);
    lv_obj_set_hidden(app->offline, true);
    lv_obj_set_hidden(app->list, true);
    lv_obj_set_hidden(app->detail, true);
}

static void show_page(air_t *app, page_t page)
{
    app->page = page;
    hide_all(app);
    if (page == PAGE_SETUP) lv_obj_set_hidden(app->setup, false);
    if (page == PAGE_TYPE) lv_obj_set_hidden(app->type, false);
    if (page == PAGE_OFFLINE) lv_obj_set_hidden(app->offline, false);
    if (page == PAGE_LIST) lv_obj_set_hidden(app->list, false);
    if (page == PAGE_UNIT) lv_obj_set_hidden(app->detail, false);
    refresh(app);
}

static void refresh(air_t *app)
{
    char text[48];

    set_text(app->url_value, app->url[0] != '\0' ? app->url : "Toque para escrever");
    set_text(app->token_value, app->token[0] != '\0' ? "Guardado" : "Toque para escrever");

    for (int i = 0; i < UNIT_COUNT; i++) {
        if (!app->climate[i].known) set_text(app->row_state[i], "Lendo...");
        else {
            snprintf(text, sizeof(text), "%s  %d°", mode_name(app->climate[i].state), app->climate[i].target);
            set_text(app->row_state[i], text);
        }
    }

    if (app->page == PAGE_UNIT) {
        const unit_state_t *unit = &app->climate[app->unit];
        set_text(app->title, units[app->unit].label);
        if (!unit->known) {
            set_text(app->mode, "Lendo...");
            set_text(app->temp, "--");
            set_text(app->now, "");
        } else {
            set_text(app->mode, mode_name(unit->state));
            snprintf(text, sizeof(text), "%d", unit->target);
            set_text(app->temp, text);
            if (unit->current != 0) snprintf(text, sizeof(text), "Agora %d°", unit->current);
            else text[0] = '\0';
            set_text(app->now, text);
        }
        set_text(lv_obj_get_child(app->power, 0),
                 unit->known && strcmp(unit->state, "off") != 0 ? "Desligar" : "Ligar");
    }
}

static void on_key(lv_event_t *event);

static void draw_keys(air_t *app)
{
    const char *characters = sets[app->set];
    int count = (int)strlen(characters);

    lv_obj_clean(app->keys_box);
    for (int i = 0; i < count; i++) {
        char glyph[2] = {characters[i], '\0'};
        lv_obj_t *key = ar_ui_pill(app->keys_box, 32, glyph, on_key, app->context);
        lv_obj_set_user_data(key, (void *)(intptr_t)i);
        lv_obj_set_style_radius(key, 8, 0);
        lv_obj_set_size(key, 32, 28);
    }
}

static void show_draft(air_t *app)
{
    char hidden[20];
    int length = (int)strlen(app->draft);

    if (app->typing == TYPE_URL) {
        const char *visible = app->draft;
        if (length > 18) visible = app->draft + length - 18;
        set_text(app->draft_label, length > 0 ? visible : "Endereço");
        return;
    }
    if (length == 0) {
        set_text(app->draft_label, "Token");
        return;
    }
    hidden[0] = '\0';
    for (int i = 0; i < length - 1 && i < 12; i++) strcat(hidden, "•");
    strncat(hidden, &app->draft[length - 1], 1);
    set_text(app->draft_label, hidden);
}

static void open_type(air_t *app, type_field_t field)
{
    app->typing = field;
    strcpy(app->draft, field == TYPE_URL ? app->url : app->token);
    app->set = 0;
    draw_keys(app);
    show_draft(app);
    show_page(app, PAGE_TYPE);
}

static bool parse_climate(air_t *app, int unit, const char *json)
{
    unit_state_t *climate = &app->climate[unit];
    int number;

    if (!json_string(json, "state", climate->state, sizeof(climate->state))) return false;
    climate->current = json_number(json, "current_temperature", &number) ? number : 0;
    climate->target = json_number(json, "temperature", &number) ? number : climate->target;
    climate->minimum = json_number(json, "min_temp", &number) ? number : TEMP_MIN_DEFAULT;
    climate->maximum = json_number(json, "max_temp", &number) ? number : TEMP_MAX_DEFAULT;
    if (climate->target < climate->minimum) climate->target = climate->minimum;
    if (climate->target > climate->maximum) climate->target = climate->maximum;
    climate->known = true;
    return true;
}

static bool begin_job(ar_app_context_t *context, job_t job)
{
    air_t *app = ar_app_data(context);
    char url[AR_APP_HTTP_URL_MAX];
    char path[80];

    if (job == JOB_PING) make_url(app, "/api/", url, sizeof(url));
    else if (job == JOB_GET) {
        snprintf(path, sizeof(path), "/api/states/%s", units[app->poll].entity);
        make_url(app, path, url, sizeof(url));
    } else if (job == JOB_COMMAND) make_url(app, app->pending_path, url, sizeof(url));
    else return false;

    if (!ar_app_http_start(context, job == JOB_COMMAND ? AR_APP_HTTP_POST : AR_APP_HTTP_GET,
                           url, app->token, job == JOB_COMMAND ? app->pending_body : NULL)) {
        return false;
    }
    app->job = job;
    return true;
}

static void start_poll(ar_app_context_t *context)
{
    air_t *app = ar_app_data(context);

    app->poll = 0;
    begin_job(context, JOB_GET);
}

static void finish_job(ar_app_context_t *context, const char *json, int status)
{
    air_t *app = ar_app_data(context);
    job_t job = app->job;

    app->job = JOB_NONE;
    ar_app_http_clear(context);

    if (job == JOB_PING) {
        if (status == 200) {
            save_login(context, app);
            show_page(app, PAGE_LIST);
            start_poll(context);
        } else {
            set_text(app->status, status == 401 ? "Token recusado" : "Casa não respondeu");
        }
        return;
    }
    if (status != 200) {
        set_text(app->status, "Casa não respondeu");
        return;
    }
    if (job == JOB_GET) {
        parse_climate(app, app->poll, json);
        refresh(app);
        app->poll++;
        if (app->poll < UNIT_COUNT) begin_job(context, JOB_GET);
        return;
    }
    if (job == JOB_COMMAND) {
        parse_climate(app, app->unit, json);
        refresh(app);
        start_poll(context);
    }
}

static void on_tick(ar_app_context_t *context)
{
    air_t *app = ar_app_data(context);
    ar_app_http_result_t result;
    char json[AR_APP_HTTP_RESPONSE_MAX + 1];
    size_t size;

    if (!login_ready(app) && app->page != PAGE_SETUP && app->page != PAGE_TYPE) {
        show_page(app, PAGE_SETUP);
        return;
    }
    if (login_ready(app) && !ar_app_online(context)) {
        if (app->page != PAGE_SETUP && app->page != PAGE_TYPE) show_page(app, PAGE_OFFLINE);
        return;
    }
    if (app->page == PAGE_OFFLINE && ar_app_online(context)) {
        show_page(app, PAGE_LIST);
        start_poll(context);
        return;
    }

    ar_app_http_result(context, &result);
    if (app->job == JOB_NONE) {
        if (app->command_waiting) {
            app->command_waiting = !begin_job(context, JOB_COMMAND);
            return;
        }
        if ((app->page == PAGE_LIST || app->page == PAGE_UNIT) && login_ready(app) && ar_app_online(context)) {
            start_poll(context);
        }
        return;
    }
    if (result.state == AR_APP_HTTP_BUSY) return;
    if (result.state == AR_APP_HTTP_DONE) {
        size = ar_app_http_read(context, json, sizeof(json) - 1);
        json[size] = '\0';
        finish_job(context, json, result.status);
        wipe(json, sizeof(json));
        return;
    }
    finish_job(context, "", 0);
}

static void on_url(lv_event_t *event)
{
    open_type(ar_app_data(lv_event_get_user_data(event)), TYPE_URL);
}

static void on_token(lv_event_t *event)
{
    open_type(ar_app_data(lv_event_get_user_data(event)), TYPE_TOKEN);
}

static void on_connect(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);

    if (!login_ready(app)) {
        set_text(app->status, "Falta o endereço ou o token");
        return;
    }
    if (!save_login(context, app)) {
        set_text(app->status, "Não foi possível guardar");
        return;
    }
    if (!ar_app_online(context)) {
        show_page(app, PAGE_OFFLINE);
        return;
    }
    set_text(app->status, "Falando com a casa...");
    begin_job(context, JOB_PING);
}

static void on_set(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);

    app->set = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(event));
    draw_keys(app);
}

static void on_key(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);
    lv_obj_t *key = lv_event_get_current_target(event);
    int index = (int)(intptr_t)lv_obj_get_user_data(key);
    int length = (int)strlen(app->draft);
    int most = app->typing == TYPE_URL ? URL_MAX : TOKEN_MAX;

    if (index < 0 || sets[app->set][index] == '\0' || length >= most) return;
    app->draft[length] = sets[app->set][index];
    app->draft[length + 1] = '\0';
    show_draft(app);
}

static void on_erase(lv_event_t *event)
{
    air_t *app = ar_app_data(lv_event_get_user_data(event));
    int length = (int)strlen(app->draft);

    if (length == 0) return;
    app->draft[length - 1] = '\0';
    show_draft(app);
}

static void on_typed(lv_event_t *event)
{
    air_t *app = ar_app_data(lv_event_get_user_data(event));

    if (app->typing == TYPE_URL) strcpy(app->url, app->draft);
    else strcpy(app->token, app->draft);
    wipe(app->draft, sizeof(app->draft));
    show_page(app, PAGE_SETUP);
}

static void on_row(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);

    app->unit = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_current_target(event));
    show_page(app, PAGE_UNIT);
}

static void on_back_list(lv_event_t *event)
{
    show_page(ar_app_data(lv_event_get_user_data(event)), PAGE_LIST);
}

static void command(ar_app_context_t *context, const char *path, const char *body)
{
    air_t *app = ar_app_data(context);

    strncpy(app->pending_path, path, sizeof(app->pending_path) - 1);
    app->pending_path[sizeof(app->pending_path) - 1] = '\0';
    strncpy(app->pending_body, body, sizeof(app->pending_body) - 1);
    app->pending_body[sizeof(app->pending_body) - 1] = '\0';
    if (app->job != JOB_NONE) {
        ar_app_http_clear(context);
        app->job = JOB_NONE;
    }
    app->command_waiting = !begin_job(context, JOB_COMMAND);
}

static void on_power(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);
    const bool on = app->climate[app->unit].known && strcmp(app->climate[app->unit].state, "off") != 0;
    char body[80];

    snprintf(body, sizeof(body), "{\"entity_id\":\"%s\"}", units[app->unit].entity);
    command(context, on ? "/api/services/climate/turn_off" : "/api/services/climate/turn_on", body);
}

static void on_cool(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    air_t *app = ar_app_data(context);
    char body[96];

    snprintf(body, sizeof(body), "{\"entity_id\":\"%s\",\"hvac_mode\":\"cool\"}", units[app->unit].entity);
    command(context, "/api/services/climate/set_hvac_mode", body);
}

static void change_temp(ar_app_context_t *context, int delta)
{
    air_t *app = ar_app_data(context);
    unit_state_t *unit = &app->climate[app->unit];
    char body[96];
    int next;

    if (!unit->known) return;
    next = unit->target + delta;
    if (next < unit->minimum) next = unit->minimum;
    if (next > unit->maximum) next = unit->maximum;
    if (next == unit->target) return;
    unit->target = next;
    refresh(app);
    snprintf(body, sizeof(body), "{\"entity_id\":\"%s\",\"temperature\":%d}", units[app->unit].entity, next);
    command(context, "/api/services/climate/set_temperature", body);
}

static void on_colder(lv_event_t *event) { change_temp(lv_event_get_user_data(event), -1); }
static void on_warmer(lv_event_t *event) { change_temp(lv_event_get_user_data(event), 1); }

static lv_obj_t *page_box(lv_obj_t *root)
{
    return ar_ui_box(root, lv_pct(100), lv_pct(100));
}

static bool air_create(ar_app_context_t *context)
{
    air_t *app = ar_app_data(context);
    lv_obj_t *root = ar_app_root(context);

    app->context = context;
    load_login(context, app);
    for (int i = 0; i < UNIT_COUNT; i++) {
        app->climate[i].minimum = TEMP_MIN_DEFAULT;
        app->climate[i].maximum = TEMP_MAX_DEFAULT;
        app->climate[i].target = 24;
    }

    app->setup = page_box(root);
    ar_ui_title(app->setup, "Casa");
    lv_obj_t *url_row = ar_ui_pill(app->setup, 240, "Endereço", on_url, context);
    lv_obj_align(url_row, LV_ALIGN_CENTER, 0, -70);
    app->url_value = ar_ui_label(app->setup, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->url_value, LV_ALIGN_CENTER, 0, -36);
    lv_obj_t *token_row = ar_ui_pill(app->setup, 240, "Token", on_token, context);
    lv_obj_align(token_row, LV_ALIGN_CENTER, 0, 0);
    app->token_value = ar_ui_label(app->setup, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->token_value, LV_ALIGN_CENTER, 0, 34);
    lv_obj_align(ar_ui_pill(app->setup, 160, "Ligar", on_connect, context), LV_ALIGN_CENTER, 0, 74);
    app->status = ar_ui_label(app->setup, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->status, LV_ALIGN_CENTER, 0, 108);

    app->type = page_box(root);
    app->draft_label = ar_ui_title(app->type, "");
    for (int i = 0; i < SET_COUNT; i++) {
        lv_obj_t *button = ar_ui_pill(app->type, 52, set_names[i], on_set, context);
        lv_obj_set_user_data(button, (void *)(intptr_t)i);
        lv_obj_align(button, LV_ALIGN_CENTER, (i - 1) * 58 - 29, -78);
    }
    app->keys_box = ar_ui_box(app->type, 300, 140);
    lv_obj_align(app->keys_box, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_flex_flow(app->keys_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(app->keys_box, 4, 0);
    lv_obj_set_style_pad_row(app->keys_box, 4, 0);
    lv_obj_align(ar_ui_pill(app->type, 100, "Apagar", on_erase, context), LV_ALIGN_CENTER, -60, 118);
    lv_obj_align(ar_ui_pill(app->type, 100, "Pronto", on_typed, context), LV_ALIGN_CENTER, 60, 118);

    app->offline = page_box(root);
    ar_ui_title(app->offline, "Ar");
    lv_obj_align(ar_ui_label(app->offline, "Sem Wi-Fi", &ar_font_22, AR_COLOR_TEXT), LV_ALIGN_CENTER, 0, -12);
    lv_obj_align(ar_ui_label(app->offline, "Ligue em Ajustes, Wi-Fi", &ar_font_16, AR_COLOR_MUTED), LV_ALIGN_CENTER, 0, 24);

    app->list = page_box(root);
    ar_ui_title(app->list, "Ar");
    for (int i = 0; i < UNIT_COUNT; i++) {
        app->rows[i] = ar_ui_pill(app->list, 240, units[i].label, on_row, context);
        lv_obj_set_user_data(app->rows[i], (void *)(intptr_t)i);
        lv_obj_align(app->rows[i], LV_ALIGN_CENTER, 0, -36 + i * 78);
        app->row_state[i] = ar_ui_label(app->list, "Lendo...", &ar_font_16, AR_COLOR_MUTED);
        lv_obj_align(app->row_state[i], LV_ALIGN_CENTER, 0, -4 + i * 78);
    }

    app->detail = page_box(root);
    app->title = ar_ui_title(app->detail, "");
    app->mode = ar_ui_label(app->detail, "", &ar_font_22, AR_COLOR_TEXT);
    lv_obj_align(app->mode, LV_ALIGN_CENTER, 0, -78);
    app->temp = ar_ui_label(app->detail, "--", &ar_font_72, AR_COLOR_TEXT);
    lv_obj_align(app->temp, LV_ALIGN_CENTER, 0, -18);
    app->now = ar_ui_label(app->detail, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->now, LV_ALIGN_CENTER, 0, 28);
    ar_ui_step_button(app->detail, "-", -110, on_colder, context);
    ar_ui_step_button(app->detail, "+", 110, on_warmer, context);
    app->power = ar_ui_pill(app->detail, 120, "Ligar", on_power, context);
    lv_obj_align(app->power, LV_ALIGN_CENTER, -66, 78);
    lv_obj_align(ar_ui_pill(app->detail, 100, "Gelo", on_cool, context), LV_ALIGN_CENTER, 66, 78);
    lv_obj_align(ar_ui_pill(app->detail, 120, "Os dois", on_back_list, context), LV_ALIGN_CENTER, 0, -108);

    ar_ui_back_button(root);
    if (!login_ready(app)) show_page(app, PAGE_SETUP);
    else if (!ar_app_online(context)) show_page(app, PAGE_OFFLINE);
    else {
        show_page(app, PAGE_LIST);
        start_poll(context);
    }
    return ar_app_every(context, POLL_MS, on_tick);
}

static void air_knob(ar_app_context_t *context, int detents)
{
    air_t *app = ar_app_data(context);

    if (app->page == PAGE_UNIT) change_temp(context, detents > 0 ? 1 : -1);
}

static void air_stop(ar_app_context_t *context)
{
    air_t *app = ar_app_data(context);

    wipe(app->token, sizeof(app->token));
    wipe(app->draft, sizeof(app->draft));
    ar_app_http_clear(context);
}

const ar_app_t app_air = {
    .manifest = {
        .id = "com.arrudeia.air",
        .name = "Ar",
        .version = "0.1.0",
        .icon = AR_ICON_WIND,
        .color = AR_COLOR_BLUE,
        .permissions = AR_PERMISSION_STORAGE | AR_PERMISSION_NETWORK,
        .hardware = AR_HARDWARE_WIFI,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(air_t),
    .create = air_create,
    .stop = air_stop,
    .knob = air_knob,
};
