#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What the platform needs from a board. Each board, and the simulator,
 * implements every function below exactly once. */

#define AR_DISPLAY_SIZE 360

typedef struct {
    const char *name;
    const char *version;  /* of the system, as in "1.2.3"; from firmware/version.txt */
} ar_board_info_t;

const ar_board_info_t *ar_hal_board(void);

/* What a board may or may not have. The display is not here: without it the
 * platform does not start. */
typedef enum {
    AR_PART_TOUCH,
    AR_PART_KNOB,
    AR_PART_KNOB_BUTTON,
    AR_PART_STORAGE,
    AR_PART_WIFI,
    AR_PART_BLUETOOTH,
    AR_PART_HAPTICS,
    AR_PART_BATTERY,  /* ready only with a calibrated reading */
    AR_PART_MOTION,
    AR_PART_SPEAKER,
    AR_PART_MICROPHONE,
    AR_PART_SD_CARD,
    AR_PART_COUNT,
} ar_part_t;

typedef enum {
    AR_PART_ABSENT,       /* not on this board, or not documented */
    AR_PART_LIMITED,      /* answers, but apps must not rely on it yet */
    AR_PART_READY,        /* no failure known; what starts on demand counts as ready */
    AR_PART_FAILED,       /* its driver did not start */
} ar_part_state_t;

/* A board states what it has. It never guesses: many parts, such as a motor,
 * cannot be detected. */
ar_part_state_t ar_hal_part(ar_part_t part);

/* Monotonic clock. */
uint32_t ar_hal_millis(void);

/* Seconds since 1970, UTC, or 0 while unknown. A board may learn it by itself
 * from the network. */
int64_t ar_hal_time(void);
void ar_hal_set_time(int64_t utc);

/* Every value of 32 bits is equally likely. */
uint32_t ar_hal_random(void);

/* Why the device started this time. */
typedef enum {
    AR_RESTART_NORMAL,  /* turned on, or restarted on purpose */
    AR_RESTART_CRASH,
    AR_RESTART_FROZEN,
    AR_RESTART_POWER_DROP,
} ar_restart_t;
ar_restart_t ar_hal_restart(void);

/* A version that was just installed by an update runs on trial: if the device
 * restarts before it is accepted, the previous version comes back. */
bool ar_hal_version_on_trial(void);
void ar_hal_version_accept(void);

/* 0 turns the backlight off, 100 is full brightness. */
void ar_hal_set_brightness(uint8_t percent);

/* Free heap in bytes, or 0 when the board cannot tell. */
size_t ar_hal_free_memory(void);

/* The scarce, fast memory. Zeros when the board cannot tell. */
typedef struct {
    size_t free;
    size_t lowest;  /* since the start */
} ar_hal_memory_t;
ar_hal_memory_t ar_hal_internal_memory(void);

/* Short critical section, safe between tasks and timer callbacks. */
void ar_hal_lock(void);
void ar_hal_unlock(void);

/* Ends the UI loop's idle wait early, because an event is waiting. */
void ar_hal_wake_ui(void);

/* Durable storage. Names have at most 15 characters. A power cut during a write
 * must leave the old value or the new one. */
bool ar_hal_store_read(const char *space, const char *key, int32_t *value);
bool ar_hal_store_write(const char *space, const char *key, int32_t value);
/* Several bytes as one value. Reading returns their number, or 0 when there is
 * no such value or it does not fit. */
size_t ar_hal_store_read_data(const char *space, const char *key, void *data, size_t capacity);
bool ar_hal_store_write_data(const char *space, const char *key, const void *data, size_t size);
