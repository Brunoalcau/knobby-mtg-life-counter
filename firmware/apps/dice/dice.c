#include "app_dice.h"
#include "ar_rings.h"

/* A coin and six dice inside the rings of light of the opening. The knob
 * chooses one and a tap rolls it: it tumbles, the rings spin with it, and all
 * slow down together. The result is drawn before anything moves, so the
 * animation cannot change it. */

#define CENTER (AR_RINGS_SIZE / 2)
#define FRAME_MS 25
#define ROLL_MS 1000
#define SETTLE_MS 600    /* the light goes out after the result */
#define FACES 16         /* how many pass by during a roll */
#define TOUCH_SIZE 176
#define CORNERS_MAX 28
#define COIN_CORNERS 28  /* a circle, once it is drawn with lines */
#define INNER 800        /* the edge inside the shape, in thousandths */
#define PREVIOUS_MAX 3
#define SOUND_HZ 1200
#define SOUND_MS 40

#define GLOW_COLOR 0x0074B4
#define LINE_COLOR 0x38D0F6
#define CORE_COLOR 0xD2FAFF

typedef struct {
    const char *name;
    int sides;
    int corners;
    int radius;
    int turn;      /* degrees from a corner pointing up */
    int shoulder;  /* how far down the side corners of a kite go */
    int drop;      /* how far down the shape goes, to look centred */
    int number_y;
} die_t;

static const die_t dice[] = {
    {"Cara ou coroa", 2, COIN_CORNERS, 70, 0, 0, 0, 0},
    {"D4", 4, 3, 78, 0, 0, 14, 20},
    {"D6", 6, 4, 80, 45, 0, 0, 0},
    {"D8", 8, 4, 78, 0, 0, 0, 0},
    {"D10", 10, 4, 76, 0, 14, -2, 4},
    {"D12", 12, 5, 76, 0, 0, 4, 4},
    {"D20", 20, 6, 78, 0, 0, 0, 0},
};
#define DICE_COUNT ((int)(sizeof(dice) / sizeof(dice[0])))
#define COIN 0
#define FIRST_CHOICE 2

/* How far each ring turns during a roll. At the end all are in place. */
static const int ring_turns[AR_RING_GROUPS] = {2600, -2100, 1700, -2600, 1500, -700};

typedef struct {
    lv_obj_t *rings;  /* NULL without memory for them */
    lv_obj_t *title;
    lv_obj_t *shape;
    lv_obj_t *number;
    lv_obj_t *hint;
    lv_obj_t *back;
    int die;
    int result;       /* 0 before the first roll */
    int previous[PREVIOUS_MAX];
    int previous_count;
    bool moving;      /* until the light settles */
    bool rolling;     /* until the result shows */
    uint32_t started_at;
    int face_step;

    /* The shape in this frame. */
    int angle;        /* degrees */
    int scale;        /* thousandths */
    int flip;         /* width of the coin, in thousandths */
} dice_app_t;

/* ---------- the shape ---------- */

static lv_point_precise_t corner(const dice_app_t *app, int index, int scale)
{
    const die_t *die = &dice[app->die];
    int still = index % die->corners * 360 / die->corners + die->turn;
    int x = die->radius * lv_trigo_sin((int16_t)still) / LV_TRIGO_SIN_MAX;
    int y = -die->radius * lv_trigo_cos((int16_t)still) / LV_TRIGO_SIN_MAX;

    if (x > 1 || x < -1) y += die->shoulder;
    x = x * scale / 1000 * app->flip / 1000;
    y = y * scale / 1000;
    int sine = lv_trigo_sin((int16_t)app->angle);
    int cosine = lv_trigo_cos((int16_t)app->angle);
    return (lv_point_precise_t){(x * cosine - y * sine) / LV_TRIGO_SIN_MAX, (x * sine + y * cosine) / LV_TRIGO_SIN_MAX};
}

static void on_draw(lv_event_t *event)
{
    static const struct { int width; uint32_t color; lv_opa_t opa; } layers[] = {
        {16, GLOW_COLOR, LV_OPA_30}, {8, GLOW_COLOR, LV_OPA_80}, {4, LINE_COLOR, LV_OPA_COVER}, {2, CORE_COLOR, LV_OPA_COVER},
    };
    const dice_app_t *app = ar_app_data(lv_event_get_user_data(event));
    const die_t *die = &dice[app->die];
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_point_precise_t outer[CORNERS_MAX + 1];
    lv_point_precise_t inner[CORNERS_MAX + 1];
    lv_draw_line_dsc_t line;
    lv_area_t area;

    lv_obj_get_coords(app->shape, &area);
    for (int i = 0; i <= die->corners; i++) {
        outer[i] = corner(app, i, app->scale);
        inner[i] = corner(app, i, app->scale * INNER / 1000);
        outer[i].x += area.x1 + TOUCH_SIZE / 2;
        outer[i].y += area.y1 + TOUCH_SIZE / 2 + die->drop;
        inner[i].x += area.x1 + TOUCH_SIZE / 2;
        inner[i].y += area.y1 + TOUCH_SIZE / 2 + die->drop;
    }
    lv_draw_line_dsc_init(&line);
    line.round_start = line.round_end = true;
    /* The other edge of the solid, with less light. */
    line.width = 2;
    line.color = lv_color_hex(LINE_COLOR);
    line.opa = LV_OPA_60;
    for (int i = 0; i < die->corners; i++) {
        line.p1 = inner[i];
        line.p2 = inner[i + 1];
        lv_draw_line(layer, &line);
        if (app->die == COIN) continue;
        line.p2 = outer[i];
        lv_draw_line(layer, &line);
    }
    for (int step = 0; step < (int)(sizeof(layers) / sizeof(layers[0])); step++) {
        line.width = layers[step].width;
        line.color = lv_color_hex(layers[step].color);
        line.opa = layers[step].opa;
        /* On the coin the ends are so close that their glow would add up. */
        line.round_start = line.round_end = app->die != COIN || line.opa == LV_OPA_COVER;
        for (int i = 0; i < die->corners; i++) {
            line.p1 = outer[i];
            line.p2 = outer[i + 1];
            lv_draw_line(layer, &line);
        }
    }
}

/* ---------- words ---------- */

static void write_face(const dice_app_t *app, int face, char *text, size_t size)
{
    if (app->die == COIN) lv_snprintf(text, size, "%s", face == 1 ? "Cara" : "Coroa");
    else lv_snprintf(text, size, "%d", face);
}

static void show_face(dice_app_t *app, int face, uint32_t color)
{
    char text[8] = "?";

    if (face > 0) write_face(app, face, text, sizeof(text));
    lv_obj_set_style_text_font(app->number, face > 0 && app->die == COIN ? &ar_font_32 : &ar_font_72, 0);
    lv_obj_set_style_text_color(app->number, lv_color_hex(color), 0);
    lv_label_set_text(app->number, text);
}

static void show_hint(dice_app_t *app)
{
    char text[48] = "Antes: ";

    if (app->previous_count == 0) {
        lv_label_set_text(app->hint, app->result == 0 ? "Toque para jogar" : "Gire para trocar");
        return;
    }
    for (int i = 0; i < app->previous_count; i++) {
        size_t used = lv_strlen(text);
        if (i > 0) used += (size_t)lv_snprintf(text + used, sizeof(text) - used, ", ");
        write_face(app, app->previous[i], text + used, sizeof(text) - used);
    }
    lv_label_set_text(app->hint, text);
}

/* The outer rings need the place of the words while they are lit. */
static void show_words(dice_app_t *app, bool visible)
{
    lv_obj_set_hidden(app->title, !visible);
    lv_obj_set_hidden(app->hint, !visible);
    lv_obj_set_hidden(app->back, !visible);
}

/* ---------- movement ---------- */

/* 0 to 1000, slower at the end. */
static int ease(int elapsed, int duration)
{
    int left = 1000 - LV_CLAMP(0, elapsed * 1000 / duration, 1000);
    return 1000 - left * left / 1000 * left / 1000;
}

/* done: of the roll. lit: light of the outer rings, 0 to 1000. */
static void draw_rings(dice_app_t *app, int done, int lit, int flash)
{
    ar_ring_t looks[AR_RING_GROUPS];
    const ar_ring_wave_t wave = {176 + (1000 - flash) * 184 / 1000, 4, flash * 220 / 1000};

    if (app->rings == NULL) return;
    for (int i = 0; i < AR_RING_GROUPS; i++) {
        bool outer = i >= AR_RING_HEAVY;
        looks[i].turn = ring_turns[i] * (done - 1000) / 1000;
        looks[i].open = AR_RINGS_FULL;
        /* The inner ones never go out. */
        looks[i].light = outer ? lit * 230 / 1000 : 120 + lit * 130 / 1000;
    }
    ar_rings_draw(app->rings, looks, &wave, flash > 0 ? 1 : 0);
}

static void rest(dice_app_t *app)
{
    app->moving = false;
    app->rolling = false;
    app->angle = 0;
    app->scale = 1000;
    app->flip = 1000;
    lv_obj_set_hidden(app->number, false);
    show_words(app, true);
    draw_rings(app, 1000, 0, 0);
    lv_obj_invalidate(app->shape);
}

static void choose(dice_app_t *app, int index)
{
    app->die = index;
    app->result = 0;
    app->previous_count = 0;
    lv_obj_align(app->number, LV_ALIGN_CENTER, 0, dice[index].number_y);
    lv_label_set_text(app->title, dice[index].name);
    show_face(app, 0, LINE_COLOR);
    show_hint(app);
    if (app->moving) rest(app);
    lv_obj_invalidate(app->shape);
}

static void on_roll(lv_event_t *event)
{
    dice_app_t *app = ar_app_data(lv_event_get_user_data(event));

    if (app->rolling) return;
    if (app->result > 0) {
        for (int i = PREVIOUS_MAX - 1; i > 0; i--) app->previous[i] = app->previous[i - 1];
        app->previous[0] = app->result;
        app->previous_count = LV_MIN(app->previous_count + 1, PREVIOUS_MAX);
    }
    app->result = ar_app_random(dice[app->die].sides) + 1;
    app->moving = true;
    app->rolling = true;
    app->face_step = -1;
    app->started_at = lv_tick_get();
    show_words(app, false);
}

static void tumble(dice_app_t *app, int elapsed)
{
    int done = ease(elapsed, ROLL_MS);
    int left = 1000 - done;
    int step = done * FACES / 1000;

    if (app->die == COIN) {
        /* Three turns in the air, and it lands flat. */
        app->flip = LV_ABS(lv_trigo_cos((int16_t)(left * 1080 / 1000 % 360))) * 1000 / LV_TRIGO_SIN_MAX;
        app->angle = left * 40 / 1000;
        /* Seen from the side, the word does not fit in it. */
        lv_obj_set_hidden(app->number, app->flip < 800);
    } else {
        app->angle = 360 - left * 720 / 1000 % 360;
    }
    /* Smaller while it is far. */
    app->scale = 1000 - left * 350 / 1000;
    if (step != app->face_step) {
        app->face_step = step;
        show_face(app, ar_app_random(dice[app->die].sides) + 1, GLOW_COLOR);
    }
    draw_rings(app, done, LV_MIN(elapsed * 1000 / 150, 1000), 0);
}

static void on_frame(ar_app_context_t *context)
{
    dice_app_t *app = ar_app_data(context);

    if (!app->moving) return;
    int elapsed = (int)lv_tick_elaps(app->started_at);
    if (elapsed < ROLL_MS) {
        tumble(app, elapsed);
        lv_obj_invalidate(app->shape);
        return;
    }
    if (app->rolling) {
        app->rolling = false;
        app->angle = 0;
        app->scale = 1000;
        app->flip = 1000;
        lv_obj_set_hidden(app->number, false);
        show_face(app, app->result, AR_COLOR_TEXT);
        show_hint(app);
        ar_app_sound(SOUND_HZ, SOUND_MS);
    }
    if (elapsed >= ROLL_MS + SETTLE_MS) {
        rest(app);
        return;
    }
    int settled = ease(elapsed - ROLL_MS, SETTLE_MS);
    draw_rings(app, 1000, 1000 - settled, 1000 - settled);
    lv_obj_invalidate(app->shape);
}

static void dice_knob(ar_app_context_t *context, int detents)
{
    dice_app_t *app = ar_app_data(context);

    choose(app, ((app->die + detents) % DICE_COUNT + DICE_COUNT) % DICE_COUNT);
    ar_app_save(context, "die", app->die);
}

static bool dice_create(ar_app_context_t *context)
{
    dice_app_t *app = ar_app_data(context);
    lv_obj_t *root = ar_app_root(context);
    int saved = (int)ar_app_load(context, "die", FIRST_CHOICE);

    app->rings = ar_rings_create(root);
    app->shape = ar_ui_box(root, TOUCH_SIZE, TOUCH_SIZE);
    lv_obj_center(app->shape);
    lv_obj_set_clickable(app->shape, true);
    lv_obj_add_event_cb(app->shape, on_draw, LV_EVENT_DRAW_MAIN, context);
    lv_obj_add_event_cb(app->shape, on_roll, LV_EVENT_CLICKED, context);
    app->number = ar_ui_label(app->shape, "", &ar_font_72, AR_COLOR_TEXT);
    app->title = ar_ui_label(root, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_align(app->title, LV_ALIGN_CENTER, 0, -156);
    app->hint = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->hint, LV_ALIGN_CENTER, 0, -134);
    app->back = ar_ui_back_button(root);
    lv_obj_align(app->back, LV_ALIGN_BOTTOM_MID, 0, -14);

    choose(app, saved >= 0 && saved < DICE_COUNT ? saved : FIRST_CHOICE);
    rest(app);
    return ar_app_every(context, FRAME_MS, on_frame);
}

const ar_app_t app_dice = {
    .manifest = {
        .id = "com.arrudeia.dice",
        .name = "Dados",
        .version = "0.2.0",
        .icon = AR_ICON_DICE,
        .color = AR_COLOR_BLUE,
        .permissions = AR_PERMISSION_STORAGE,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(dice_app_t),
    .create = dice_create,
    .knob = dice_knob,
};
