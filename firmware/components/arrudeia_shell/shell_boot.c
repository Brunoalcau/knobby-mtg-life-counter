#include "shell_screens.h"
#include "ar_hal.h"
#include "ar_rings.h"
#include "ar_ui.h"

/* Rings of light assemble themselves around the centre, four seats close
 * around them, and the name lights up in the middle. Follows the clock, so a
 * slow frame does not delay the Home. */
#define FRAME_MS 25
#define TOTAL_MS 2600
#define NAME_AT_MS 1150
#define LETTER_MS 60
#define FADE_MS 260
#define SLOGAN_AT_MS 1750
#define FLASH_AT_MS 1700
#define FLASH_MS 500
/* A turn made while the board was still starting arrives now: it was not meant
 * to skip what nobody had seen yet. */
#define KNOB_FROM_MS 300

_Static_assert(AR_RINGS_SIZE == AR_DISPLAY_SIZE, "the rings are drawn for this display");

typedef struct {
    const char *text;
    uint32_t color;
} letter_t;

static const letter_t letters[] = {
    {"A", AR_COLOR_PURPLE}, {"r", AR_COLOR_YELLOW}, {"r", AR_COLOR_BLUE}, {"u", AR_COLOR_GREEN},
    {"d", AR_COLOR_GREEN},  {"e", AR_COLOR_RED},    {"i", AR_COLOR_TEXT}, {"a", AR_COLOR_PURPLE},
};
#define LETTER_COUNT ((int)(sizeof(letters) / sizeof(letters[0])))

/* They begin `turn` away from their place, and open from the top. */
static const struct {
    int appears_ms;
    int open_ms;
    int turn;  /* negative goes the other way */
} groups[AR_RING_GROUPS] = {
    [AR_RING_METER] = {0, 500, 900},
    [AR_RING_BEADS] = {150, 600, -1300},
    [AR_RING_HEAVY] = {250, 700, 760},
    [AR_RING_RULER] = {450, 700, -900},
    [AR_RING_ARCS] = {650, 650, 512},  /* one for each side of the table */
    [AR_RING_SEATS] = {800, 850, 0},
};

static lv_obj_t *rings;
static lv_obj_t *labels[LETTER_COUNT];
static lv_obj_t *slogan;
static lv_timer_t *timer;
static uint32_t started_at;
static int now_ms;

/* How much of something is done: 0 to 1000, slower at the end. */
static int progress(int from, int duration)
{
    int left = 1000 - LV_CLAMP(0, (now_ms - from) * 1000 / duration, 1000);
    return 1000 - left * left / 1000 * left / 1000;
}

static void draw_rings(void)
{
    int flash = now_ms < FLASH_AT_MS ? 0 : 1000 - progress(FLASH_AT_MS, FLASH_MS);
    ar_ring_t looks[AR_RING_GROUPS];
    ar_ring_wave_t waves[2];
    int wave_count = 0;

    for (int i = 0; i < AR_RING_GROUPS; i++) {
        int turn = groups[i].turn;
        /* They keep turning, slowly, after they arrive. */
        int drift = turn > 0 ? -now_ms / 40 : turn < 0 ? now_ms / 40 : 0;
        looks[i].turn = turn * (1000 - progress(groups[i].appears_ms, 1700)) / 1000 + drift;
        looks[i].open = progress(groups[i].appears_ms, groups[i].open_ms) * AR_RINGS_FULL / 1000;
        looks[i].light = 216 + flash * 110 / 1000;
    }
    /* The centre beats until the name takes its place. */
    if (now_ms < NAME_AT_MS) {
        int beat = now_ms % 460;
        waves[wave_count++] = (ar_ring_wave_t){0, 3, 255};
        waves[wave_count++] = (ar_ring_wave_t){beat * 100 / 460, 2, 200 * (460 - beat) / 460};
    }
    /* Everything is in place: a wave goes out. */
    if (flash > 0) waves[wave_count++] = (ar_ring_wave_t){180 + (1000 - flash) * 180 / 1000, 4, flash * 200 / 1000};
    ar_rings_draw(rings, looks, waves, wave_count);
}

/* ---------- screen ---------- */

static void finish(void)
{
    ar_nav_replace(&shell_home_screen, NULL);
}

static void on_frame(lv_timer_t *unused)
{
    (void)unused;
    now_ms = (int)lv_tick_elaps(started_at);
    if (now_ms >= TOTAL_MS) {
        finish();
        return;
    }
    if (rings != NULL) draw_rings();
    for (int i = 0; i < LETTER_COUNT; i++) {
        lv_obj_set_style_text_opa(labels[i], (lv_opa_t)(progress(NAME_AT_MS + i * LETTER_MS, FADE_MS) * 255 / 1000), 0);
    }
    lv_obj_set_style_text_opa(slogan, (lv_opa_t)(progress(SLOGAN_AT_MS, FADE_MS) * 255 / 1000), 0);
}

static void on_clicked(lv_event_t *event)
{
    (void)event;
    finish();
}

static void boot_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    rings = ar_rings_create(root);  /* without memory for it, the name alone */

    lv_obj_t *name = ar_ui_box(root, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(name, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(name, 2, 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -14);
    for (int i = 0; i < LETTER_COUNT; i++) {
        labels[i] = ar_ui_label(name, letters[i].text, &ar_font_32, letters[i].color);
        lv_obj_set_style_text_opa(labels[i], LV_OPA_TRANSP, 0);
    }

    slogan = ar_ui_label(root, "Todo mundo\nna roda.", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_set_style_text_opa(slogan, LV_OPA_TRANSP, 0);
    lv_obj_align(slogan, LV_ALIGN_CENTER, 0, 30);

    started_at = lv_tick_get();
    timer = lv_timer_create(on_frame, FRAME_MS, NULL);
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
    if (lv_tick_elaps(started_at) >= KNOB_FROM_MS) finish();
}

const ar_screen_t shell_boot_screen = {
    .name = "boot",
    .create = boot_create,
    .destroy = boot_destroy,
    .knob = boot_knob,
};
