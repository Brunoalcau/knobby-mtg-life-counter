#pragma once

/* Measurements printed to the serial log every five seconds. */

/* Driver side. */
void metrics_detent(void);
void metrics_frame_start(void);
void metrics_frame_done(void);  /* interrupt safe */

/* UI loop side. */
void metrics_input_handled(void);  /* right before the pass that handles input */
void metrics_interactive(void);    /* the Home is on screen; only the first call counts */
void metrics_report_if_due(void);
