#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A private link between a few devices that are close to each other. One opens
 * the room and the others join it with its code. Each board, and the simulator,
 * implements every function below. None of them blocks.
 *
 * Only who has the code can take part or read the messages. The code must never
 * reach the log. Messages arrive whole and in order, or the link is lost. */

#define AR_ROOM_CODE_DIGITS 8
#define AR_ROOM_GUESTS_MAX 3
#define AR_ROOM_MESSAGE_MAX 240

typedef enum {
    AR_ROOM_OFF,
    AR_ROOM_OPENING,
    AR_ROOM_OPEN,
    AR_ROOM_JOINING,
    AR_ROOM_JOINED,
    AR_ROOM_LOST,        /* was in; tries again by itself */
    AR_ROOM_NOT_FOUND,
    AR_ROOM_WRONG_CODE,
    AR_ROOM_FULL,
    AR_ROOM_FAILED,
} ar_room_state_t;

typedef struct {
    ar_room_state_t state;
    char code[AR_ROOM_CODE_DIGITS + 1];  /* of the room this device opened */
    /* One per place of the room this device opened. 0: empty. Another number
     * means that someone else, or the same one again, is there now. */
    uint16_t visit[AR_ROOM_GUESTS_MAX];
} ar_room_status_t;

/* False when this device cannot do it. The other calls do nothing then. */
bool ar_hal_room_available(void);
void ar_hal_room_open(void);
void ar_hal_room_join(const char *code);
/* Delivers what was already sent, then leaves. */
void ar_hal_room_close(void);
void ar_hal_room_status(ar_room_status_t *status);

/* place: of the guest, or 0 for a guest to talk to the host. False if it could
 * not be sent; the link to that place is lost then. */
bool ar_hal_room_send(int place, const void *message, size_t size);
/* Returns the size of the next message, or 0 when there is none. message has
 * room for AR_ROOM_MESSAGE_MAX bytes. */
size_t ar_hal_room_receive(int *place, void *message);
