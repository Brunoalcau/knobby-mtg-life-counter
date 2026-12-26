#include "ar_app.h"
#include "ar_app_internal.h"
#include "ar_parts.h"

#include <stdio.h>
#include <string.h>

static const ar_app_t *apps[AR_APPS_MAX];
static int app_count;

static uint32_t hash_id(const char *id)
{
    uint32_t hash = 2166136261u;  /* FNV-1a */
    for (; *id != '\0'; id++) hash = (hash ^ (uint8_t)*id) * 16777619u;
    return hash;
}

/* Ids are longer than a storage name may be, so the space uses their hash. */
void ar_app_storage_space(const ar_app_t *app, char space[AR_APP_SPACE_SIZE])
{
    snprintf(space, AR_APP_SPACE_SIZE, "app_%08x", (unsigned)hash_id(app->manifest.id));
}

static bool has_text(const char *text)
{
    return text != NULL && text[0] != '\0';
}

bool ar_app_register(const ar_app_t *app)
{
    if (app == NULL || app_count == AR_APPS_MAX) return false;
    if (!has_text(app->manifest.id) || !has_text(app->manifest.name)) return false;
    if (app->create == NULL || app->manifest.sdk_version != AR_SDK_VERSION) return false;
    if (app->manifest.hardware >> AR_PART_COUNT != 0) return false;
    for (int i = 0; i < app_count; i++) {
        /* Also refuses two ids that would share one storage space. */
        if (hash_id(apps[i]->manifest.id) == hash_id(app->manifest.id)) return false;
    }
    apps[app_count++] = app;
    return true;
}

int ar_app_count(void)
{
    return app_count;
}

const ar_app_t *ar_app_at(int index)
{
    return index >= 0 && index < app_count ? apps[index] : NULL;
}
