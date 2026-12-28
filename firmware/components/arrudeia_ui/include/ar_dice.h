#pragma once

#include "lvgl.h"

/* A coin and six dice as solids of light, inside the rings of the opening. A
 * tap rolls. For any app that needs dice: what a result means is up to it. */

#define AR_DICE_COUNT 7  /* coin, D4, D6, D8, D10, D12, D20 */
#define AR_DICE_USUAL 2

typedef struct {
    int die;     /* which one to begin with */
    int facing;  /* degrees clockwise that the reader is turned */
    int (*random)(int count);  /* 0 to count - 1 */
    void (*landed)(void);      /* the result is on the display; may be NULL */
} ar_dice_setup_t;

/* Fills the display. Uses about 1.3 MB until it is deleted. NULL without
 * memory; without memory for the drawing only, the words tell the result. */
lv_obj_t *ar_dice_create(lv_obj_t *parent, const ar_dice_setup_t *setup);
/* Turned to the reader and hidden during a roll. For the buttons of the app. */
lv_obj_t *ar_dice_words(lv_obj_t *dice);
/* The next dice, or the ones before. Cancels a roll. Returns the die. */
int ar_dice_turn(lv_obj_t *dice, int detents);
