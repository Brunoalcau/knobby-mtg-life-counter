#include "ar_storage.h"
#include "ar_hal.h"

#include <string.h>

#define PENDING_MAX 16
#define NAME_MAX_LENGTH 15

typedef struct {
    char space[NAME_MAX_LENGTH + 1];
    char key[NAME_MAX_LENGTH + 1];
    int32_t value;
} pending_t;

static pending_t pending[PENDING_MAX];
static int pending_count;
static uint32_t oldest_ms;  /* first unsaved change, or last failed attempt */

static pending_t *find_pending(const char *space, const char *key)
{
    for (int i = 0; i < pending_count; i++) {
        if (strcmp(pending[i].space, space) == 0 && strcmp(pending[i].key, key) == 0) {
            return &pending[i];
        }
    }
    return NULL;
}

int32_t ar_storage_get(const char *space, const char *key, int32_t fallback)
{
    const pending_t *change = find_pending(space, key);
    int32_t value;

    if (change != NULL) return change->value;
    return ar_hal_store_read(space, key, &value) ? value : fallback;
}

bool ar_storage_set(const char *space, const char *key, int32_t value)
{
    pending_t *change = find_pending(space, key);
    int32_t saved;

    if (strlen(space) > NAME_MAX_LENGTH || strlen(key) > NAME_MAX_LENGTH) return false;
    if (change != NULL) {
        change->value = value;
        return true;
    }
    if (ar_hal_store_read(space, key, &saved) && saved == value) return true;

    if (pending_count == PENDING_MAX) ar_storage_commit();
    if (pending_count == PENDING_MAX) return false;

    if (pending_count == 0) oldest_ms = ar_hal_millis();
    change = &pending[pending_count++];
    strcpy(change->space, space);
    strcpy(change->key, key);
    change->value = value;
    return true;
}

bool ar_storage_commit(void)
{
    int kept = 0;

    for (int i = 0; i < pending_count; i++) {
        if (!ar_hal_store_write(pending[i].space, pending[i].key, pending[i].value)) {
            pending[kept++] = pending[i];
        }
    }
    pending_count = kept;
    oldest_ms = ar_hal_millis();
    return kept == 0;
}

void ar_storage_process(void)
{
    if (pending_count == 0) return;
    if (ar_hal_millis() - oldest_ms >= AR_STORAGE_DELAY_MS) ar_storage_commit();
}
