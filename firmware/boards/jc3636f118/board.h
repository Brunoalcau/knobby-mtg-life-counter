#pragma once

/* Guition JC3636F118 (ESP32-S31). Starts storage, display, touch, knob and
 * backlight, and implements ar_hal.h. Call once, from the UI task. */
void board_start(void);
