#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Call once, after LVGL, the display and the apps are registered. */
void ar_shell_start(void);

/* One pass of the UI loop: input, navigation, drawing and saving. Returns how
 * many milliseconds the caller may wait before the next pass. */
uint32_t ar_shell_step(void);

/* True once the Home has been reached. */
bool ar_shell_ready(void);
