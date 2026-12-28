#include "life_app.h"

#include <string.h>

/* The life of everyone during this game. It is written down at a fixed pace;
 * when there is no more room, every other point goes away and the pace halves,
 * so any game fits in one key. */

#define KEY_GRAPH "graph"
#define GRAPH_VERSION 1
#define FIRST_STEP_S 15

_Static_assert(sizeof(life_graph_t) == 248 && sizeof(life_graph_t) <= AR_APP_DATA_MAX, "one game in one key");
_Static_assert(LIFE_GRAPH_MAX % 2 == 0, "it is halved");

static uint8_t shown_life(const life_state_t *now, int player)
{
    return (uint8_t)LV_CLAMP(0, now->life[player], UINT8_MAX);
}

void life_graph_restart(life_app_t *app)
{
    memset(&app->graph, 0, sizeof(app->graph));
}

void life_graph_load(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_graph_t *graph = &app->graph;
    bool read = ar_app_load_data(context, KEY_GRAPH, graph, sizeof(*graph)) == sizeof(*graph);

    /* Of another game, if it goes further than this one. */
    if (!read || graph->version != GRAPH_VERSION || graph->count == 0 || graph->count > LIFE_GRAPH_MAX || graph->step == 0 ||
        graph->from + (uint32_t)(graph->count - 1) * graph->step > app->times.total + FIRST_STEP_S) {
        life_graph_restart(app);
    }
}

void life_graph_second(ar_app_context_t *context)
{
    life_app_t *app = ar_app_data(context);
    life_graph_t *graph = &app->graph;

    /* A number still being turned is not a life anyone had. */
    if (life_in_room(app) || app->move_left_ms > 0) return;
    if (graph->count == 0) *graph = (life_graph_t){.version = GRAPH_VERSION, .step = FIRST_STEP_S, .from = app->times.total};
    if (app->times.total < graph->from + (uint32_t)graph->count * graph->step) return;
    if (graph->count == LIFE_GRAPH_MAX) {
        for (int i = 0; i < LIFE_GRAPH_MAX / 2; i++) memcpy(graph->life[i], graph->life[i * 2], sizeof(graph->life[i]));
        graph->count = LIFE_GRAPH_MAX / 2;
        graph->step = (uint16_t)LV_MIN(graph->step * 2, UINT16_MAX);
        if (app->times.total < graph->from + (uint32_t)graph->count * graph->step) return;
    }
    for (int i = 0; i < LIFE_PLAYERS_MAX; i++) graph->life[graph->count][i] = shown_life(&app->game.now, i);
    graph->count++;
    ar_app_save_data(context, KEY_GRAPH, graph, sizeof(*graph));
}

/* ---------- the page ---------- */

#define PLOT_WIDTH 232
#define PLOT_HEIGHT 128
#define PLOT_X 12   /* of its middle; the numbers are on the left */
#define PLOT_Y -26
#define LINE_WIDTH 4

static void on_done(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    const life_app_t *app = ar_app_data(context);
    life_open_page(context, app->graph_back);
}

void life_open_graph(lv_event_t *event)
{
    ar_app_context_t *context = lv_event_get_user_data(event);
    life_app_t *app = ar_app_data(context);

    app->graph_back = app->page;
    life_open_page(context, PAGE_GRAPH);
}

static void add_level(lv_obj_t *box, int value, int most)
{
    int y = PLOT_Y + PLOT_HEIGHT / 2 - value * PLOT_HEIGHT / most;
    lv_obj_t *line = ar_ui_box(box, PLOT_WIDTH, 1);
    lv_obj_t *number = ar_ui_label(box, "", &ar_font_16, AR_COLOR_MUTED);

    lv_obj_set_style_bg_color(line, lv_color_hex(AR_COLOR_DISABLED), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_60, 0);
    lv_obj_align(line, LV_ALIGN_CENTER, PLOT_X, y);
    life_set_number(number, value);
    lv_obj_align(number, LV_ALIGN_CENTER, PLOT_X - PLOT_WIDTH / 2 - 18, y);
}

void life_graph_build(ar_app_context_t *context, lv_obj_t *box)
{
    life_app_t *app = ar_app_data(context);
    const life_state_t *now = &app->game.now;
    const life_graph_t *graph = &app->graph;
    uint32_t span = LV_MAX(app->times.total - graph->from, 1);
    int most = LV_MAX(now->start, 1);
    char clock[12];

    for (int player = 0; player < now->players; player++) {
        most = LV_MAX(most, shown_life(now, player));
        for (int i = 0; i < graph->count; i++) most = LV_MAX(most, graph->life[i][player]);
    }
    life_clock_text(app->times.total, clock, sizeof(clock));
    app->title = ar_ui_title(box, "");
    lv_label_set_text_fmt(app->title, "Vida • %s", clock);
    add_level(box, 0, most);
    add_level(box, most / 2, most);
    add_level(box, most, most);
    for (int player = 0; player < now->players; player++) {
        lv_point_precise_t *points = app->graph_points[player];
        lv_obj_t *line = lv_line_create(box);
        int x = player * 70 - (now->players - 1) * 35;

        /* The last point is now. */
        for (int i = 0; i <= graph->count; i++) {
            bool last = i == graph->count;
            uint32_t at = last ? span : LV_MIN((uint32_t)i * graph->step, span);
            int life = last ? shown_life(now, player) : graph->life[i][player];
            points[i].x = LINE_WIDTH + (int32_t)(at * PLOT_WIDTH / span);
            points[i].y = LINE_WIDTH + PLOT_HEIGHT - life * PLOT_HEIGHT / most;
        }
        lv_obj_set_size(line, PLOT_WIDTH + 2 * LINE_WIDTH, PLOT_HEIGHT + 2 * LINE_WIDTH);
        lv_obj_align(line, LV_ALIGN_CENTER, PLOT_X, PLOT_Y);
        lv_obj_set_clickable(line, false);
        lv_obj_set_style_line_width(line, LINE_WIDTH, 0);
        lv_obj_set_style_line_rounded(line, true, 0);
        lv_obj_set_style_line_color(line, life_text_color(app, player), 0);
        lv_line_set_points(line, points, (uint32_t)graph->count + 1);

        lv_obj_t *name = ar_ui_label(box, life_seat_short(app, player), &ar_font_16, 0);
        lv_obj_set_style_text_color(name, life_text_color(app, player), 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_size(name, 68, 20);
        lv_obj_align(name, LV_ALIGN_CENTER, x, 62);
        lv_obj_t *life = ar_ui_label(box, "", &ar_font_16, AR_COLOR_TEXT);
        life_set_number(life, now->life[player]);
        lv_obj_align(life, LV_ALIGN_CENTER, x, 84);
    }
    life_add_done(context, box, "Pronto", on_done);
}
