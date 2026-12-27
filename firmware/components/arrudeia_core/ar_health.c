#include "ar_health.h"
#include "ar_hal.h"

#define SPACE "system"
#define KEY "crashes"

static int32_t crashes;
static bool safe_mode;
static bool on_trial;
static uint32_t started_ms;

void ar_health_start(void)
{
    int32_t saved = 0;

    ar_hal_store_read(SPACE, KEY, &saved);
    crashes = ar_hal_restart() != AR_RESTART_NORMAL ? saved + 1 : 0;
    safe_mode = crashes >= AR_HEALTH_CRASHES_MAX;
    on_trial = ar_hal_version_on_trial();
    started_ms = ar_hal_millis();
    /* Written now: the next crash may come before any delayed write. */
    if (crashes != saved) ar_hal_store_write(SPACE, KEY, crashes);
}

bool ar_health_safe_mode(void)
{
    return safe_mode;
}

uint32_t ar_health_trial_left_ms(void)
{
    uint32_t used = ar_hal_millis() - started_ms;
    if (!on_trial) return 0;
    return used < AR_HEALTH_STABLE_MS ? AR_HEALTH_STABLE_MS - used : 1;  /* accepted in the next step */
}

void ar_health_process(void)
{
    if (crashes == 0 && !on_trial) return;
    if (ar_hal_millis() - started_ms < AR_HEALTH_STABLE_MS) return;
    if (on_trial) ar_hal_version_accept();
    if (crashes != 0) ar_hal_store_write(SPACE, KEY, 0);
    on_trial = false;
    crashes = 0;
}
