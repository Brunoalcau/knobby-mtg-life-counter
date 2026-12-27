#include "ar_hal_room.h"

/* Not on this board yet: the link between two boards was never tested. */

bool ar_hal_room_available(void) { return false; }
void ar_hal_room_open(void) {}
void ar_hal_room_join(const char *code) { (void)code; }
void ar_hal_room_close(void) {}
void ar_hal_room_status(ar_room_status_t *status) { *status = (ar_room_status_t){.state = AR_ROOM_OFF}; }

bool ar_hal_room_send(int place, const void *message, size_t size)
{
    (void)place;
    (void)message;
    (void)size;
    return false;
}

size_t ar_hal_room_receive(int *place, void *message)
{
    (void)place;
    (void)message;
    return 0;
}
