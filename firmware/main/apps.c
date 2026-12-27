#include "apps.h"
#include "app_flags.h"
#include "ar_app.h"

#include "app_air.h"
#include "app_clock.h"
#include "app_demo.h"
#include "app_dice.h"
#include "app_life.h"
#include "app_media.h"

#include <stdio.h>
#include <stdlib.h>

/* The only list of apps. To add one, create apps/<name>, add it here and give
 * it a line in app_flags.h, which says who appears. */
static const ar_app_t *const apps[] = {
#if APP_DEMO
    &app_demo,
#endif
#if APP_MEDIA
    &app_media,
#endif
#if APP_DICE
    &app_dice,
#endif
#if APP_LIFE
    &app_life,
#endif
#if APP_CLOCK
    &app_clock,
#endif
#if APP_AIR
    &app_air,
#endif
};

void apps_register(void)
{
    for (size_t i = 0; i < sizeof(apps) / sizeof(apps[0]); i++) {
        if (!ar_app_register(apps[i])) {
            /* A bad manifest is a build mistake; do not hide it. */
            printf("E: app %u refused: check id, name, create and sdk_version\n", (unsigned)i);
            abort();
        }
    }
}
