#ifndef LV_CONF_H
#define LV_CONF_H

/* Only what differs from LVGL's defaults. Used by the board and the simulator. */

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

/* 62 frames per second at most. */
#define LV_DEF_REFR_PERIOD 16

/* A failed allocation or bad argument stops with a trace, not in silence. */
#define LV_ASSERT_CUSTOM_INCLUDE "ar_lv_assert.h"

#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(ar_font_16)
#define LV_FONT_DEFAULT &ar_font_16

#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0

#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0

#endif
