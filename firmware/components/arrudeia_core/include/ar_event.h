#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Bounded queue from drivers and services to the UI task. */

typedef enum {
    AR_EVENT_KNOB,    /* value: detents, positive is clockwise */
    AR_EVENT_COMMIT,  /* save pending settings now, e.g. before power off */
} ar_event_type_t;

typedef struct {
    ar_event_type_t type;
    int32_t value;
    uint32_t time_ms;
} ar_event_t;

/* Callable from any task or timer callback. Consecutive knob events are added
 * together, so fast rotation never fills the queue. Returns false, and counts
 * the loss, when the queue is full. */
bool ar_event_post(ar_event_type_t type, int32_t value);

/* UI task only. */
bool ar_event_take(ar_event_t *event);

uint32_t ar_event_dropped(void);
