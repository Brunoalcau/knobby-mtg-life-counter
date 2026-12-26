#include "intro.h"

// Forward declaration
extern void back_to_main(void);

lv_obj_t *screen_intro = NULL;

static lv_obj_t *intro_letters[INTRO_CHAR_COUNT];
static uint8_t intro_step = 0;
static lv_timer_t *intro_timer = NULL;

static const char *intro_text[INTRO_CHAR_COUNT] = {"A", "r", "r", "u", "d", "e", "i", "a"};
static const uint32_t intro_colors[INTRO_CHAR_COUNT] = {0x9C5CFF, 0xF6C945, 0x42A5F5, 0x06D6A0, 0x06D6A0, 0xE53935, 0xFFFFFF, 0x9C5CFF};
static const lv_coord_t intro_x[INTRO_CHAR_COUNT] = {48, 86, 118, 150, 186, 222, 254, 286};

void refresh_intro_ui(void)
{
    int i;

    for (i = 0; i < INTRO_CHAR_COUNT; i++) {
        if (intro_letters[i] == NULL) continue;

        if (i < intro_step) {
            lv_obj_clear_flag(intro_letters[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(intro_letters[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

/* Ends the intro now. Does nothing before knob_intro_init() has run or
   after the intro is over, so it is safe to call from any input event. */
void knob_intro_skip(void)
{
    if (intro_timer == NULL || lv_scr_act() != screen_intro) return;
    lv_timer_pause(intro_timer);
    back_to_main();
}

static void intro_timer_cb(lv_timer_t *timer)
{
    (void)timer;

    if (intro_step < INTRO_CHAR_COUNT) {
        intro_step++;
        refresh_intro_ui();
        return;
    }

    knob_intro_skip();
}

static void intro_clicked_cb(lv_event_t *e)
{
    (void)e;
    knob_intro_skip();
}

void build_intro_screen(void)
{
    int i;

    screen_intro = lv_obj_create(NULL);
    lv_obj_set_size(screen_intro, 360, 360);
    lv_obj_set_style_bg_color(screen_intro, lv_color_black(), 0);
    lv_obj_set_style_border_width(screen_intro, 0, 0);
    lv_obj_set_scrollbar_mode(screen_intro, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(screen_intro, intro_clicked_cb, LV_EVENT_CLICKED, NULL);

    for (i = 0; i < INTRO_CHAR_COUNT; i++) {
        intro_letters[i] = lv_label_create(screen_intro);
        lv_label_set_text(intro_letters[i], intro_text[i]);
        lv_obj_set_style_text_color(intro_letters[i], lv_color_hex(intro_colors[i]), 0);
        lv_obj_set_style_text_font(intro_letters[i], &lv_font_montserrat_32, 0);
        lv_obj_set_pos(intro_letters[i], intro_x[i], 146);
        lv_obj_add_flag(intro_letters[i], LV_OBJ_FLAG_HIDDEN);
    }

    refresh_intro_ui();
}

void knob_intro_init(void)
{
    intro_step = 0;
    refresh_intro_ui();
    intro_timer = lv_timer_create(intro_timer_cb, 500, NULL);
    if (intro_timer != NULL) {
        lv_timer_ready(intro_timer);
    }
}
