#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What the platform needs from a board. Each board, and the simulator,
 * implements every function below exactly once. */

#define AR_DISPLAY_SIZE 360

typedef struct {
    const char *name;
    bool has_haptics;
    bool has_battery;     /* true only with a calibrated reading */
    bool has_knob_button;
} ar_board_info_t;

const ar_board_info_t *ar_hal_board(void);

/* Monotonic clock. */
uint32_t ar_hal_millis(void);

/* True when this start follows a crash, a hang or a power drop, and not a
 * person turning the device on. */
bool ar_hal_crashed(void);

/* 0 turns the backlight off, 100 is full brightness. */
void ar_hal_set_brightness(uint8_t percent);

/* Free heap in bytes, or 0 when the board cannot tell. */
size_t ar_hal_free_memory(void);

/* Short critical section, safe between tasks and timer callbacks. */
void ar_hal_lock(void);
void ar_hal_unlock(void);

/* Ends the UI loop's idle wait early, because an event is waiting. */
void ar_hal_wake_ui(void);

/* Durable storage. Names have at most 15 characters. */
bool ar_hal_store_read(const char *space, const char *key, int32_t *value);
bool ar_hal_store_write(const char *space, const char *key, int32_t value);
