#include "app_demo.h"

/* Reference app. A wheel of dots: the knob moves the lit one, a tap changes
 * its colour, and both are remembered. While nobody touches it, the lit dot
 * breathes, which exercises the app timer. */

#define DOT_COUNT 12
#define DOT_SIZE 22
#define WHEEL_RADIUS 104
#define CENTER_SIZE 130
#define BREATH_MS 600

static const uint32_t colors[] = {
    AR_COLOR_PURPLE, AR_COLOR_BLUE, AR_COLOR_GREEN, AR_COLOR_YELLOW, AR_COLOR_RED,
};
#define COLOR_COUNT ((int)(sizeof(colors) / sizeof(colors[0])))

typedef struct {
    lv_obj_t *dots[DOT_COUNT];
    int position;
    int color;
    bool dimmed;
} demo_t;

static int wrap(int value, int count)
{
    return (value % count + count) % count;
}

static void paint(demo_t *demo, int index)
{
    bool lit = index == demo->position;
    lv_obj_set_style_bg_color(demo->dots[index],
                              lv_color_hex(lit ? colors[demo->color] : AR_COLOR_TRACK), 0);
    lv_obj_set_style_bg_opa(demo->dots[index], lit && demo->dimmed ? LV_OPA_60 : LV_OPA_COVER, 0);
}

static void on_breath(ar_app_context_t *app)
{
    demo_t *demo = ar_app_data(app);
    demo->dimmed = !demo->dimmed;
    paint(demo, demo->position);
}

static void on_tap(lv_event_t *event)
{
    ar_app_context_t *app = lv_event_get_user_data(event);
    demo_t *demo = ar_app_data(app);

    demo->color = wrap(demo->color + 1, COLOR_COUNT);
    paint(demo, demo->position);
    ar_app_save(app, "color", demo->color);
}

static void demo_knob(ar_app_context_t *app, int detents)
{
    demo_t *demo = ar_app_data(app);
    int previous = demo->position;

    demo->position = wrap(previous + detents, DOT_COUNT);
    demo->dimmed = false;
    paint(demo, previous);
    paint(demo, demo->position);
    ar_app_save(app, "position", demo->position);
}

static bool demo_create(ar_app_context_t *app)
{
    demo_t *demo = ar_app_data(app);
    lv_obj_t *root = ar_app_root(app);

    demo->position = wrap((int)ar_app_load(app, "position", 0), DOT_COUNT);
    demo->color = wrap((int)ar_app_load(app, "color", 0), COLOR_COUNT);

    for (int i = 0; i < DOT_COUNT; i++) {
        int angle = i * 360 / DOT_COUNT;
        demo->dots[i] = ar_ui_circle(root, DOT_SIZE, AR_COLOR_TRACK);
        lv_obj_align(demo->dots[i], LV_ALIGN_CENTER,
                     WHEEL_RADIUS * lv_trigo_sin((int16_t)angle) / LV_TRIGO_SIN_MAX,
                     -WHEEL_RADIUS * lv_trigo_cos((int16_t)angle) / LV_TRIGO_SIN_MAX - 26);
        paint(demo, i);
    }

    lv_obj_t *center = ar_ui_circle(root, CENTER_SIZE, AR_COLOR_SURFACE);
    lv_obj_align(center, LV_ALIGN_CENTER, 0, -26);
    lv_obj_set_style_bg_color(center, lv_color_hex(AR_COLOR_FOCUS), LV_STATE_PRESSED);
    lv_obj_set_clickable(center, true);
    lv_obj_add_event_cb(center, on_tap, LV_EVENT_CLICKED, app);
    lv_obj_center(ar_ui_label(center, "Gire a roda\nou toque", &ar_font_16, AR_COLOR_TEXT));

    ar_ui_back_button(root);
    return ar_app_every(app, BREATH_MS, on_breath);
}

const ar_app_t app_demo = {
    .manifest = {
        .id = "com.arrudeia.demo",
        .name = "Demo",
        .version = "0.1.0",
        .icon = AR_ICON_WHEEL,
        .color = AR_COLOR_PURPLE,
        .permissions = AR_PERMISSION_STORAGE,
        .sdk_version = AR_SDK_VERSION,
    },
    .data_size = sizeof(demo_t),
    .create = demo_create,
    .knob = demo_knob,
};
