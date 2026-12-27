#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Small settings with delayed writes. UI task only.
 *
 * A change reaches Flash at most AR_STORAGE_DELAY_MS after it was made. That
 * is also the most that a sudden power cut can lose. A cut never leaves half a
 * value, but it can fall between two values: what must change together belongs
 * in one ar_storage_set_data(). */
#define AR_STORAGE_DELAY_MS 2000
#define AR_STORAGE_DATA_MAX 256  /* bytes; a Home Assistant token fits in one key */

/* Names have at most 15 characters. */
int32_t ar_storage_get(const char *space, const char *key, int32_t fallback);
bool ar_storage_set(const char *space, const char *key, int32_t value);

/* Returns the number of bytes, or 0 when nothing was saved or it does not fit. */
size_t ar_storage_get_data(const char *space, const char *key, void *data, size_t capacity);
bool ar_storage_set_data(const char *space, const char *key, const void *data, size_t size);

/* Writes what is due. Call from the UI loop. */
void ar_storage_process(void);

/* Writes everything now. Returns false if something is still not saved; it
 * stays pending and is tried again later. */
bool ar_storage_commit(void);
