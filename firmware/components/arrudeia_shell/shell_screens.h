#pragma once

#include "ar_nav.h"

extern const ar_screen_t shell_boot_screen;
extern const ar_screen_t shell_home_screen;
extern const ar_screen_t shell_settings_screen;
extern const ar_screen_t shell_brightness_screen;
extern const ar_screen_t shell_rest_screen;
extern const ar_screen_t shell_system_screen;
extern const ar_screen_t shell_update_screen;
/* Asks to keep the device on while a new version is on trial. Closes by itself. */
extern const ar_screen_t shell_finishing_screen;
extern const ar_screen_t shell_parts_screen;
extern const ar_screen_t shell_sound_screen;
extern const ar_screen_t shell_microphone_screen;
extern const ar_screen_t shell_motion_screen;
extern const ar_screen_t shell_vibration_screen;
extern const ar_screen_t shell_card_screen;
extern const ar_screen_t shell_battery_screen;
extern const ar_screen_t shell_bluetooth_screen;
extern const ar_screen_t shell_diagnostics_screen;
extern const ar_screen_t shell_wifi_screen;
extern const ar_screen_t shell_networks_screen;
/* arg: the ar_wifi_network_t to join; read only while the screen opens. */
extern const ar_screen_t shell_password_screen;

/* Applies the saved brightness to the backlight. */
void shell_brightness_restore(void);
void shell_brightness_open(void);
/* Percentage of the chosen brightness; 0 turns the backlight off. */
void shell_brightness_scale(int percent);

/* Loads the saved time until the display goes off. */
void shell_rest_restore(void);
/* Dims, turns off or wakes the display. Call after LVGL has read the touch. */
void shell_rest_process(void);
/* The knob turned. True if the display was off, so the turn only wakes it. */
bool shell_rest_wake(void);
/* Whether picking up the device also wakes it. Saved. */
bool shell_rest_wakes_on_motion(void);
void shell_rest_wake_on_motion(bool wakes);

/* Applies the saved volume. */
void shell_sound_restore(void);

/* Turns Wi-Fi on if it was left on. Returns at once. */
void shell_wifi_restore(void);
void shell_bluetooth_restore(void);
