#include "shell_screens.h"
#include "ar_hal_devices.h"
#include "ar_ui.h"

/* A bubble that follows the tilt, and whether moving wakes the display. */

#define REFRESH_MS 40
#define RING_SIZE 132
#define BUBBLE_SIZE 34
#define REACH ((RING_SIZE - BUBBLE_SIZE) / 2)

static lv_obj_t *bubble;
static lv_obj_t *message;
static lv_obj_t *wake_label;
static lv_timer_t *timer;

static void refresh(lv_timer_t *unused)
{
    ar_motion_t motion;
    bool known = ar_hal_motion(&motion);
    (void)unused;

    lv_obj_set_hidden(bubble, !known);
    lv_obj_set_hidden(message, known);
    if (known) {
        lv_obj_align(bubble, LV_ALIGN_CENTER, LV_CLAMP(-REACH, motion.x * REACH / 1000, REACH),
                     LV_CLAMP(-REACH, motion.y * REACH / 1000, REACH));
    }
}

static void draw_wake(void)
{
    lv_label_set_text(wake_label, shell_rest_wakes_on_motion() ? "Acender ao pegar: sim" : "Acender ao pegar: não");
}

static void on_wake(lv_event_t *event)
{
    (void)event;
    shell_rest_wake_on_motion(!shell_rest_wakes_on_motion());
    draw_wake();
}

static void motion_create(lv_obj_t *root, void *arg)
{
    (void)arg;
    ar_ui_title(root, "Movimento");
    lv_obj_t *ring = ar_ui_circle(root, RING_SIZE, AR_COLOR_SURFACE);
    lv_obj_align(ring, LV_ALIGN_CENTER, 0, -36);
    bubble = ar_ui_circle(ring, BUBBLE_SIZE, AR_COLOR_BLUE);
    message = ar_ui_label(ring, "Sem leitura", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_center(message);

    lv_obj_t *wake = ar_ui_pill(root, 220, "", on_wake, NULL);
    lv_obj_align(wake, LV_ALIGN_CENTER, 0, 66);
    wake_label = lv_obj_get_child(wake, 0);
    ar_ui_back_button(root);
    draw_wake();
    refresh(NULL);
    timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void motion_destroy(void *arg)
{
    (void)arg;
    lv_timer_delete(timer);
}

const ar_screen_t shell_motion_screen = {
    .name = "motion",
    .create = motion_create,
    .destroy = motion_destroy,
};
