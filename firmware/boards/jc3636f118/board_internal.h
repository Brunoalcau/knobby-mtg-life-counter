#pragma once

/* Each call logs its own failure. The display is required and aborts; the
 * others leave that input or service unavailable. */
void display_start(void);
void touch_start(void);
void knob_start(void);
void backlight_start(void);
void store_start(void);
