#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Safe mode: after AR_HEALTH_CRASHES_MAX crashes in a row, the system starts
 * without apps and without Wi-Fi, instead of restarting forever.
 *
 * A crash only counts if it comes before AR_HEALTH_STABLE_MS of use. Turning
 * the device off and on is not a crash, so that is also how to leave.
 *
 * The same time of use accepts a version that is on trial after an update. */
#define AR_HEALTH_CRASHES_MAX 3
#define AR_HEALTH_STABLE_MS 30000

/* Call once, when storage is ready and before the apps are registered. */
void ar_health_start(void);

bool ar_health_safe_mode(void);

/* Until the version on trial is accepted; 0 when there is no trial. Turning the
 * device off before that brings the previous version back. */
uint32_t ar_health_trial_left_ms(void);

/* Call from the UI loop. */
void ar_health_process(void);
