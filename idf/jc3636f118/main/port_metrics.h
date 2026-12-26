#pragma once

#include <stdbool.h>

/* Measured timings, printed to the serial log every few seconds.
 * Times count from esp_timer start, so ROM and bootloader are not included. */

/* Encoder timer task: a detent was detected. */
void metrics_detent(void);
/* UI task: all detents queued so far have been handled. */
void metrics_input_handled(void);
/* UI task: LVGL starts rendering a frame. */
void metrics_frame_start(void);
/* Transfer-done interrupt (or UI task on error): the frame is on the panel. */
void metrics_frame_done(void);
/* UI task: the home screen is up and accepts input. Only the first call counts. */
void metrics_interactive(void);
/* UI task: print a report when one is due. */
void metrics_report_if_due(void);
