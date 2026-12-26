#include "ar_event.h"
#include "ar_hal.h"

#define QUEUE_LENGTH 16

static ar_event_t queue[QUEUE_LENGTH];
static uint32_t head;   /* next to take */
static uint32_t count;
static uint32_t dropped;

bool ar_event_post(ar_event_type_t type, int32_t value)
{
    uint32_t now = ar_hal_millis();
    bool accepted = true;

    ar_hal_lock();
    ar_event_t *last = count > 0 ? &queue[(head + count - 1) % QUEUE_LENGTH] : NULL;
    if (type == AR_EVENT_KNOB && last != NULL && last->type == AR_EVENT_KNOB) {
        last->value += value;
    } else if (count < QUEUE_LENGTH) {
        queue[(head + count) % QUEUE_LENGTH] = (ar_event_t){type, value, now};
        count++;
    } else {
        dropped++;
        accepted = false;
    }
    ar_hal_unlock();

    if (accepted) ar_hal_wake_ui();
    return accepted;
}

bool ar_event_take(ar_event_t *event)
{
    bool found = false;

    ar_hal_lock();
    if (count > 0) {
        *event = queue[head];
        head = (head + 1) % QUEUE_LENGTH;
        count--;
        found = true;
    }
    ar_hal_unlock();
    return found;
}

uint32_t ar_event_dropped(void)
{
    ar_hal_lock();
    uint32_t value = dropped;
    ar_hal_unlock();
    return value;
}
