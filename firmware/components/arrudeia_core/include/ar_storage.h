#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Small settings with delayed writes. UI task only.
 *
 * A change reaches Flash at most AR_STORAGE_DELAY_MS after it was made. That
 * is also the most that a sudden power cut can lose. */
#define AR_STORAGE_DELAY_MS 2000

/* Names have at most 15 characters. */
int32_t ar_storage_get(const char *space, const char *key, int32_t fallback);
bool ar_storage_set(const char *space, const char *key, int32_t value);

/* Writes what is due. Call from the UI loop. */
void ar_storage_process(void);

/* Writes everything now. Returns false if something is still not saved; it
 * stays pending and is tried again later. */
bool ar_storage_commit(void);
