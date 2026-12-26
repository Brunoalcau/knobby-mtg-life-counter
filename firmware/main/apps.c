#include "apps.h"
#include "ar_app.h"

#include "app_demo.h"
#include "app_dice.h"
#include "app_media.h"

#include <stdio.h>
#include <stdlib.h>

/* The only list of apps. To add one, create apps/<name> and add it here. */
static const ar_app_t *const apps[] = {
    &app_demo,
    &app_media,
    &app_dice,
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
