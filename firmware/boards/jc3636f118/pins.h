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

#define PIN_MOTION_SDA 42
#define PIN_MOTION_SCL 43

#define PIN_SPEAKER_BIT_CLOCK 53
#define PIN_SPEAKER_WORD_SELECT 51
#define PIN_SPEAKER_DATA 52
#define PIN_SPEAKER_AMPLIFIER 50  /* high turns it on */

#define PIN_MICROPHONE_CLOCK 39
#define PIN_MICROPHONE_DATA 37

#define PIN_CARD_CLOCK 24
#define PIN_CARD_COMMAND 25
#define PIN_CARD_D0 20
#define PIN_CARD_D1 21
#define PIN_CARD_D2 22
#define PIN_CARD_D3 23

#define PIN_SUPPLY_SENSE 55
