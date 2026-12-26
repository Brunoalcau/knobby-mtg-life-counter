#include "shell_screens.h"
#include "ar_ui.h"

/* The name appears letter by letter inside a ring that closes with it, then
 * the slogan. 1.3 s in total. */
#define STEP_MS 80
#define RING_SIZE 300
#define SLOGAN_STEP 8
#define LAST_STEP 16

typedef struct {
    const char *text;
    uint32_t color;
} letter_t;

static const letter_t letters[] = {
    {"A", AR_COLOR_PURPLE}, {"r", AR_COLOR_YELLOW}, {"r", AR_COLOR_BLUE}, {"u", AR_COLOR_GREEN},
    {"d", AR_COLOR_GREEN},  {"e", AR_COLOR_RED},    {"i", AR_COLOR_TEXT}, {"a", AR_COLOR_PURPLE},
};
#define LETTER_COUNT ((int)(sizeof(letters) / sizeof(letters[0])))

static lv_obj_t *labels[LETTER_COUNT];
static lv_obj_t *ring;
static lv_obj_t *slogan;
static lv_timer_t *timer;
static int step;

static void finish(void)
{
    ar_nav_replace(&shell_home_screen, NULL);
}

static void on_step(lv_timer_t *unused)
{
    (void)unused;
    if (step < LETTER_COUNT) {
        lv_obj_set_style_text_opa(labels[step], LV_OPA_COVER, 0);
        lv_arc_set_value(ring, step + 1);
    }
    step++;
    if (step == SLOGAN_STEP) lv_obj_set_style_text_opa(slogan, LV_OPA_COVER, 0);
    if (step >= LAST_STEP) finish();
}

static void on_clicked(lv_event_t *event)
{
    (void)event;
    finish();
}

static void boot_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ring = ar_ui_edge_arc(root, 0, LETTER_COUNT, AR_COLOR_PURPLE);
    lv_obj_set_size(ring, RING_SIZE, RING_SIZE);
    lv_obj_set_style_arc_width(ring, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring, 4, LV_PART_INDICATOR);
    lv_arc_set_rotation(ring, 270);
    lv_arc_set_bg_angles(ring, 0, 360);

    lv_obj_t *name = ar_ui_box(root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(name, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(name, 3, 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -10);
    for (int i = 0; i < LETTER_COUNT; i++) {
        labels[i] = ar_ui_label(name, letters[i].text, &ar_font_32, letters[i].color);
        lv_obj_set_style_text_opa(labels[i], LV_OPA_TRANSP, 0);
    }

    slogan = ar_ui_label(root, "Todo mundo na roda.", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_set_style_text_opa(slogan, LV_OPA_TRANSP, 0);
    lv_obj_align(slogan, LV_ALIGN_CENTER, 0, 30);

    step = 0;
    timer = lv_timer_create(on_step, STEP_MS, NULL);
    lv_obj_set_clickable(root, true);
    lv_obj_add_event_cb(root, on_clicked, LV_EVENT_CLICKED, NULL);
}

static void boot_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

static void boot_knob(void *arg, int detents)
{
    (void)arg;
    (void)detents;
    finish();
}

const ar_screen_t shell_boot_screen = {
    .name = "boot",
    .create = boot_create,
    .destroy = boot_destroy,
    .knob = boot_knob,
};
