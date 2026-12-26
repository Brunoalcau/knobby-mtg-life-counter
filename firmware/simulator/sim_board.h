#pragma once

#include "ar_hal.h"

#include <stdbool.h>
#include <stdint.h>

/* Desktop board: LVGL display in memory, one pointer and storage in memory.
 * The program using it owns the clock. */

extern uint32_t sim_now_ms;
extern uint16_t sim_pixels[AR_DISPLAY_SIZE * AR_DISPLAY_SIZE];  /* RGB565 */

typedef struct {
    int x;
    int y;
    bool pressed;
} sim_pointer_t;
extern sim_pointer_t sim_pointer;

extern bool sim_crashed;  /* what ar_hal_crashed() answers */
extern uint8_t sim_brightness;
/* Makes storage writes fail, as a worn or full Flash would. */
extern bool sim_store_broken;
extern int sim_store_writes;

/* The only password the made-up networks accept. */
#define SIM_WIFI_PASSWORD "arrudeia1"

void sim_board_start(void);
