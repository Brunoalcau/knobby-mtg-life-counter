#include "ar_nav.h"

typedef struct {
    const ar_screen_t *screen;
    void *arg;
    lv_obj_t *root;
} entry_t;

typedef enum { REQUEST_NONE, REQUEST_PUSH, REQUEST_REPLACE, REQUEST_POP, REQUEST_RESET } request_t;

static entry_t stack[AR_NAV_DEPTH_MAX];
static int depth;
static request_t request;
static entry_t requested;
static void (*swipe_down)(void);
static bool gestures_blocked;

static void show(const entry_t *entry)
{
    lv_screen_load(entry->root);
    if (entry->screen->show != NULL) entry->screen->show(entry->arg);
}

static void hide(const entry_t *entry)
{
    if (entry->screen->hide != NULL) entry->screen->hide(entry->arg);
}

static void destroy(const entry_t *entry)
{
    if (entry->screen->destroy != NULL) entry->screen->destroy(entry->arg);
    lv_obj_delete(entry->root);
}

static void on_gesture(lv_event_t *event)
{
    lv_indev_t *indev = lv_indev_active();
    (void)event;

    if (indev == NULL || gestures_blocked) return;
    lv_dir_t direction = lv_indev_get_gesture_dir(indev);
    if (direction == LV_DIR_RIGHT) ar_nav_pop();
    else if (direction == LV_DIR_BOTTOM && swipe_down != NULL) swipe_down();
    else return;
    /* The finger is still down: do not let its release click something. */
    lv_indev_wait_release(indev);
}

static void create(entry_t *entry)
{
    entry->root = lv_obj_create(NULL);
    lv_obj_remove_style_all(entry->root);
    lv_obj_set_style_bg_color(entry->root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(entry->root, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(entry->root, false);
    lv_obj_add_event_cb(entry->root, on_gesture, LV_EVENT_GESTURE, NULL);
    entry->screen->create(entry->root, entry->arg);
}

static bool accept(request_t kind, const ar_screen_t *screen, void *arg)
{
    if (request != REQUEST_NONE) return false;
    request = kind;
    requested = (entry_t){.screen = screen, .arg = arg};
    return true;
}

bool ar_nav_push(const ar_screen_t *screen, void *arg)
{
    if (depth == AR_NAV_DEPTH_MAX) return false;
    return accept(REQUEST_PUSH, screen, arg);
}

bool ar_nav_replace(const ar_screen_t *screen, void *arg)
{
    if (depth == 0) return false;
    return accept(REQUEST_REPLACE, screen, arg);
}

bool ar_nav_pop(void)
{
    return depth > 1 && accept(REQUEST_POP, NULL, NULL);
}

bool ar_nav_reset(void)
{
    return depth > 1 && accept(REQUEST_RESET, NULL, NULL);
}

void ar_nav_on_swipe_down(void (*callback)(void))
{
    swipe_down = callback;
}

void ar_nav_block_gestures(bool blocked)
{
    gestures_blocked = blocked;
}

void ar_nav_knob(int detents)
{
    /* A detent made for the old screen must not act on the next one. */
    if (depth == 0 || request != REQUEST_NONE || detents == 0) return;
    const entry_t *top = &stack[depth - 1];
    if (top->screen->knob != NULL) top->screen->knob(top->arg, detents);
}

static void close_above(int new_depth)
{
    hide(&stack[depth - 1]);
    show(&stack[new_depth - 1]);
    while (depth > new_depth) destroy(&stack[--depth]);
}

void ar_nav_process(void)
{
    request_t kind = request;
    entry_t next = requested;

    if (kind == REQUEST_NONE) return;
    if (kind == REQUEST_POP) {
        close_above(depth - 1);
    } else if (kind == REQUEST_RESET) {
        close_above(1);
    } else {
        if (depth > 0) hide(&stack[depth - 1]);
        create(&next);
        if (kind == REQUEST_REPLACE) {
            entry_t old = stack[depth - 1];
            stack[depth - 1] = next;
            show(&next);
            destroy(&old);
        } else {
            stack[depth++] = next;
            show(&next);
        }
    }
    /* Requests made by the callbacks above are dropped on purpose: the screen
     * that made them is still being changed. */
    request = REQUEST_NONE;
}

const ar_screen_t *ar_nav_current(void)
{
    return depth > 0 ? stack[depth - 1].screen : NULL;
}

int ar_nav_depth(void)
{
    return depth;
}
