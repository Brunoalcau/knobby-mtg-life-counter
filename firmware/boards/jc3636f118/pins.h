#pragma once

/* Sources and open questions: docs/audit/HARDWARE_VALIDATION.md. */

#define PIN_LCD_SCK 12
#define PIN_LCD_CS 13
#define PIN_LCD_D0 14
#define PIN_LCD_D1 15
#define PIN_LCD_D2 16
#define PIN_LCD_D3 17
#define PIN_LCD_RESET 18
#define PIN_LCD_BACKLIGHT 5

#define PIN_TOUCH_SCL 10
#define PIN_TOUCH_SDA 11
#define PIN_TOUCH_RESET 9
#define PIN_TOUCH_INTERRUPT 8

/* Each direction pulses its own pin. Two vendor files swap them: confirm the
 * direction on the board. */
#define PIN_KNOB_CLOCKWISE 7
#define PIN_KNOB_COUNTERCLOCKWISE 6
