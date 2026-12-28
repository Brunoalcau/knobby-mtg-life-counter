#pragma once

#include "ar_hal.h"

#include "driver/i2c_master.h"

#include <stdbool.h>

/* Each call logs its own failure. The display is required and aborts; the
 * others leave that input or service unavailable. */
void display_start(void);
void touch_hold_reset(void);              /* before touch_start(), so the wait overlaps other parts */
bool touch_start(void);
i2c_master_bus_handle_t touch_bus(void);  /* NULL if it did not start */
bool knob_start(void);
void backlight_start(void);
void store_start(void);
/* Absent when no chip answers: units are sold with and without them. */
ar_part_state_t motion_start(void);
ar_part_state_t haptics_start(i2c_master_bus_handle_t bus);
bool supply_start(void);
bool speaker_start(void);

/* For parts that start on demand: whether the last start worked. Any task. */
void board_part_started(ar_part_t part, bool ok);
