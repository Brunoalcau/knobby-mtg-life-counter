#include "ar_storage.h"
#include "ar_hal.h"

#include <string.h>

#define PENDING_MAX 16
#define NAME_MAX_LENGTH 15

typedef struct {
    char space[NAME_MAX_LENGTH + 1];
    char key[NAME_MAX_LENGTH + 1];
    size_t size;  /* of the data, or 0 for a number */
    union {
        int32_t number;
        uint8_t data[AR_STORAGE_DATA_MAX];
    };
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

    if (change != NULL) return change->size == 0 ? change->number : fallback;
    return ar_hal_store_read(space, key, &value) ? value : fallback;
}

size_t ar_storage_get_data(const char *space, const char *key, void *data, size_t capacity)
{
    const pending_t *change = find_pending(space, key);

    if (change == NULL) return ar_hal_store_read_data(space, key, data, capacity);
    if (change->size > capacity) return 0;
    memcpy(data, change->data, change->size);
    return change->size;
}

static bool names_fit(const char *space, const char *key)
{
    return strlen(space) <= NAME_MAX_LENGTH && strlen(key) <= NAME_MAX_LENGTH;
}

static pending_t *add_pending(const char *space, const char *key)
{
    if (pending_count == PENDING_MAX) ar_storage_commit();
    if (pending_count == PENDING_MAX) return NULL;

    if (pending_count == 0) oldest_ms = ar_hal_millis();
    pending_t *change = &pending[pending_count++];
    strcpy(change->space, space);
    strcpy(change->key, key);
    return change;
}

bool ar_storage_set(const char *space, const char *key, int32_t value)
{
    pending_t *change = find_pending(space, key);
    int32_t saved;

    if (!names_fit(space, key)) return false;
    if (change == NULL) {
        if (ar_hal_store_read(space, key, &saved) && saved == value) return true;
        change = add_pending(space, key);
        if (change == NULL) return false;
    }
    change->size = 0;
    change->number = value;
    return true;
}

bool ar_storage_set_data(const char *space, const char *key, const void *data, size_t size)
{
    pending_t *change = find_pending(space, key);
    uint8_t saved[AR_STORAGE_DATA_MAX];

    if (!names_fit(space, key) || size == 0 || size > AR_STORAGE_DATA_MAX) return false;
    if (change == NULL) {
        if (ar_hal_store_read_data(space, key, saved, sizeof(saved)) == size && memcmp(saved, data, size) == 0) return true;
        change = add_pending(space, key);
        if (change == NULL) return false;
    }
    change->size = size;
    memcpy(change->data, data, size);
    return true;
}

static bool write_change(const pending_t *change)
{
    if (change->size == 0) return ar_hal_store_write(change->space, change->key, change->number);
    return ar_hal_store_write_data(change->space, change->key, change->data, change->size);
}

bool ar_storage_commit(void)
{
    int kept = 0;

    for (int i = 0; i < pending_count; i++) {
        if (!write_change(&pending[i])) pending[kept++] = pending[i];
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
