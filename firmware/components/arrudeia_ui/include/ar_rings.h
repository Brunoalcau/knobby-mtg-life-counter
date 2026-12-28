#pragma once

#include "lvgl.h"

#include <stdint.h>

/* Rings of light around the centre of the display, for the opening and for
 * apps. They are drawn ready-made; what changes is how each group of rings is
 * turned, how much of it is open, and its light. The whole display is drawn
 * each time: call ar_rings_draw only when something moves. */

#define AR_RINGS_SIZE 360
#define AR_RINGS_FULL 1024     /* a whole turn, and a ring that is all open */
#define AR_RINGS_AS_DRAWN 256  /* the usual light */
#define AR_RINGS_MIDDLE 174    /* across the empty middle, in pixels */

typedef enum {
    AR_RING_METER,  /* from 88 px of the centre; inside it is empty */
    AR_RING_BEADS,
    AR_RING_HEAVY,  /* from 121 px */
    AR_RING_RULER,
    AR_RING_ARCS,
    AR_RING_SEATS,
    AR_RING_GROUPS,
} ar_ring_group_t;

typedef struct {
    int turn;   /* clockwise, in parts of AR_RINGS_FULL; any number */
    int open;   /* 0 to AR_RINGS_FULL, clockwise from the top */
    int light;  /* 0 is off */
} ar_ring_t;

/* A circle of light over the rings. radius and width in half pixels. */
typedef struct {
    int radius;
    int width;
    int light;  /* 0 to 255 */
} ar_ring_wave_t;

/* Uses about 760 KB until it is deleted. NULL if there is no memory: whoever
 * calls goes on without the rings. Does not take touches. */
lv_obj_t *ar_rings_create(lv_obj_t *parent);
void ar_rings_draw(lv_obj_t *rings, const ar_ring_t groups[AR_RING_GROUPS], const ar_ring_wave_t *waves, int wave_count);
/* After ar_rings_draw: fills the middle with AR_RINGS_MIDDLE lines of as many
 * pixels, each 0 to 255, in the colours of the rings. The corners are not used. */
void ar_rings_draw_middle(lv_obj_t *rings, const uint8_t *light);
