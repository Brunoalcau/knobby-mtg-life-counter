#include "ar_health.h"
#include "ar_hal.h"

#define SPACE "system"
#define KEY "crashes"

static int32_t crashes;
static bool safe_mode;
static uint32_t started_ms;

void ar_health_start(void)
{
    int32_t saved = 0;

    ar_hal_store_read(SPACE, KEY, &saved);
    crashes = ar_hal_crashed() ? saved + 1 : 0;
    safe_mode = crashes >= AR_HEALTH_CRASHES_MAX;
    started_ms = ar_hal_millis();
    /* Written now: the next crash may come before any delayed write. */
    if (crashes != saved) ar_hal_store_write(SPACE, KEY, crashes);
}

bool ar_health_safe_mode(void)
{
    return safe_mode;
}

void ar_health_process(void)
{
    if (crashes == 0 || ar_hal_millis() - started_ms < AR_HEALTH_STABLE_MS) return;
    crashes = 0;
    ar_hal_store_write(SPACE, KEY, 0);
}
