#pragma once

#include "lvgl.h"

#include <stdbool.h>

/* Stack of screens. UI task only.
 *
 * Requests are applied by ar_nav_process(), never inside an LVGL callback, so
 * a button may safely close the screen it belongs to. Only one request is
 * accepted per pass; a second tap during a change is ignored. */

#define AR_NAV_DEPTH_MAX 8

typedef struct {
    const char *name;
    /* Builds the widgets inside root. Required. */
    void (*create)(lv_obj_t *root, void *arg);
    /* Became visible, for the first time or again. */
    void (*show)(void *arg);
    /* No longer visible: covered, or about to be destroyed. */
    void (*hide)(void *arg);
    /* Release what create() made. LVGL widgets are deleted afterwards. */
    void (*destroy)(void *arg);
    /* detents: positive is clockwise. */
    void (*knob)(void *arg, int detents);
} ar_screen_t;

bool ar_nav_push(const ar_screen_t *screen, void *arg);
bool ar_nav_replace(const ar_screen_t *screen, void *arg);
/* Ignored on the first screen. */
bool ar_nav_pop(void);
/* Back to the first screen. */
bool ar_nav_reset(void);

/* Called when the finger swipes down. Swiping right always goes back. */
void ar_nav_on_swipe_down(void (*callback)(void));
/* While rearranging the Home, a drag must not count as a swipe. */
void ar_nav_block_gestures(bool blocked);

void ar_nav_knob(int detents);
void ar_nav_process(void);

const ar_screen_t *ar_nav_current(void);
int ar_nav_depth(void);
