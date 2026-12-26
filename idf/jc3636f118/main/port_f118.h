#pragma once

/* Brings up display, touch and encoder of the JC3636F118 and registers them
 * with LVGL. Call once from the UI task, before knob_gui(). Aborts if the
 * display cannot start; a missing touch controller is only logged. */
void f118_hardware_init(void);
