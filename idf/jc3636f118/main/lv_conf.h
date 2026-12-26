/* LVGL settings for the S31 port: the shared configuration plus the few
 * values that differ on this board. No include guard of its own is needed
 * beyond this one; the shared file has its own. */
#ifndef ARRUDEIA_F118_LV_CONF_H
#define ARRUDEIA_F118_LV_CONF_H

#include "../../../arrudeia/lv_conf.h"

/* Use the system heap (internal RAM first, PSRAM for large blocks). */
#undef LV_USE_STDLIB_MALLOC
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB

/* 25 ms caps the shared configuration at 40 FPS. */
#undef LV_DEF_REFR_PERIOD
#define LV_DEF_REFR_PERIOD 16

#undef LV_BUILD_EXAMPLES
#define LV_BUILD_EXAMPLES 0
#undef LV_BUILD_DEMOS
#define LV_BUILD_DEMOS 0

#endif
