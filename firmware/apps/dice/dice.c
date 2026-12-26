#include "app_dice.h"

/* A coin and six dice. The knob chooses one and a tap rolls it. The result is
 * drawn before the numbers start to spin, so the animation cannot change it. */

#define SHAPE_SIZE 184
#define SHAPE_Y -20
#define OUTLINE_WIDTH 6
#define COIN_SIZE 156
#define CORNERS_MAX 6
#define SPIN_MS 60
#define SPIN_STEPS 9
#define PREVIOUS_MAX 3
#define SOUND_HZ 1200
#define SOUND_MS 40

typedef struct {
    const char *name;
    int sides;
    uint32_t color;
    int corners;   /* 0 for the round coin */
    int radius;
    int turn;      /* degrees from a corner pointing up */
    int shoulder;  /* how far down the side corners of a kite go */
    int drop;      /* how far down the shape goes, to look centred */
    int number_y;
} die_t;

static const die_t dice[] = {
    {"Cara ou coroa", 2, AR_COLOR_YELLOW, 0, 0, 0, 0, 0, 0},
    {"D4", 4, AR_COLOR_GREEN, 3, 94, 0, 0, 20, 24},
    {"D6", 6, AR_COLOR_BLUE, 4, 92, 45, 0, 0, 0},
    {"D8", 8, AR_COLOR_PURPLE, 4, 82, 0, 0, 0, 0},
    {"D10", 10, AR_COLOR_RED, 4, 82, 0, 18, 0, 8},
    {"D12", 12, AR_COLOR_ORANGE, 5, 84, 0, 0, 6, 8},
    {"D20", 20, AR_COLOR_PURPLE, 6, 82, 0, 0, 0, 0},
};
#define DICE_COUNT ((int)(sizeof(dice) / sizeof(dice[0])))
#define COIN 0
#define FIRST_CHOICE 2

typedef struct {
    lv_obj_t *title;
    lv_obj_t *coin;
    lv_obj_t *outline;
    lv_obj_t *number;
    lv_obj_t *hint;
    lv_point_precise_t corners[CORNERS_MAX + 1];
    int die;
    int result;  /* 0 before the first roll */
    int previous[PREVIOUS_MAX];
    int previous_count;
    int spin_left;
} dice_app_t;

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

static void choose(dice_app_t *app, int index)
{
    const die_t *die = &dice[index];

    app->die = index;
    app->result = 0;
    app->previous_count = 0;
    app->spin_left = 0;
    lv_obj_set_hidden(app->coin, die->corners > 0);
    lv_obj_set_hidden(app->outline, die->corners == 0);
    for (int i = 0; i <= die->corners && die->corners > 0; i++) {
        int angle = i % die->corners * 360 / die->corners + die->turn;
        int x = die->radius * lv_trigo_sin((int16_t)angle) / LV_TRIGO_SIN_MAX;
        int y = -die->radius * lv_trigo_cos((int16_t)angle) / LV_TRIGO_SIN_MAX;
        if (x != 0) y += die->shoulder;
        app->corners[i] = (lv_point_precise_t){SHAPE_SIZE / 2 + x, SHAPE_SIZE / 2 + y + die->drop};
    }
    if (die->corners > 0) lv_line_set_points(app->outline, app->corners, (uint32_t)die->corners + 1);
    lv_obj_set_style_line_color(app->outline, lv_color_hex(die->color), 0);
    lv_obj_align(app->number, LV_ALIGN_CENTER, 0, die->number_y);
    lv_label_set_text(app->title, die->name);
    show_face(app, 0, AR_COLOR_MUTED);
    show_hint(app);
}

static void on_roll(lv_event_t *event)
{
    dice_app_t *app = ar_app_data(lv_event_get_user_data(event));

    if (app->spin_left > 0) return;
    if (app->result > 0) {
        for (int i = PREVIOUS_MAX - 1; i > 0; i--) app->previous[i] = app->previous[i - 1];
        app->previous[0] = app->result;
        app->previous_count = LV_MIN(app->previous_count + 1, PREVIOUS_MAX);
    }
    app->result = ar_app_random(dice[app->die].sides) + 1;
    app->spin_left = SPIN_STEPS;
    lv_label_set_text(app->hint, "");
}

static void on_spin(ar_app_context_t *context)
{
    dice_app_t *app = ar_app_data(context);

    if (app->spin_left == 0) return;
    app->spin_left--;
    if (app->spin_left > 0) {
        show_face(app, ar_app_random(dice[app->die].sides) + 1, AR_COLOR_DISABLED);
        return;
    }
    show_face(app, app->result, AR_COLOR_TEXT);
    show_hint(app);
    ar_app_sound(SOUND_HZ, SOUND_MS);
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

    app->title = ar_ui_title(root, "");
    lv_obj_t *shape = ar_ui_box(root, SHAPE_SIZE, SHAPE_SIZE);
    lv_obj_align(shape, LV_ALIGN_CENTER, 0, SHAPE_Y);
    lv_obj_set_clickable(shape, true);
    lv_obj_add_event_cb(shape, on_roll, LV_EVENT_CLICKED, context);
    app->coin = ar_ui_circle(shape, COIN_SIZE, AR_COLOR_BACKGROUND);
    lv_obj_center(app->coin);
    lv_obj_set_style_border_width(app->coin, OUTLINE_WIDTH, 0);
    lv_obj_set_style_border_color(app->coin, lv_color_hex(dice[COIN].color), 0);
    lv_obj_set_clickable(app->coin, false);
    app->outline = lv_line_create(shape);
    lv_obj_set_style_line_width(app->outline, OUTLINE_WIDTH, 0);
    lv_obj_set_style_line_rounded(app->outline, true, 0);
    app->number = ar_ui_label(shape, "", &ar_font_72, AR_COLOR_TEXT);
    app->hint = ar_ui_label(root, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(app->hint, LV_ALIGN_CENTER, 0, 86);
    ar_ui_back_button(root);

    choose(app, saved >= 0 && saved < DICE_COUNT ? saved : FIRST_CHOICE);
    return ar_app_every(context, SPIN_MS, on_spin);
}

const ar_app_t app_dice = {
    .manifest = {
        .id = "com.arrudeia.dice",
        .name = "Dados",
        .version = "0.1.0",
        .icon = AR_ICON_DICE,
        .color = AR_COLOR_BLUE,
        .permissions = AR_PERMISSION_STORAGE,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(dice_app_t),
    .create = dice_create,
    .knob = dice_knob,
};
