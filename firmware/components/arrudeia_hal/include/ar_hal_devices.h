#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Parts that a board may lack; ask ar_hal_part() first. Each board, and the
 * simulator, implements every function below. None of them blocks for long:
 * slow work goes on elsewhere and its answer shows up later. UI task only. */

/* ---------- motion ---------- */

/* Thousandths of gravity. Lying flat with the display up, z is about 1000. */
typedef struct {
    int x;
    int y;
    int z;
} ar_motion_t;

/* False when there is no reading. */
bool ar_hal_motion(ar_motion_t *motion);

/* ---------- vibration ---------- */

typedef enum {
    AR_VIBRATION_TICK,  /* one step of the knob */
    AR_VIBRATION_LONG,  /* about a second, to be noticed */
} ar_vibration_t;

/* Replaces the one in progress. */
void ar_hal_vibrate(ar_vibration_t vibration);

/* ---------- speaker ---------- */

void ar_hal_sound_volume(uint8_t percent);
/* Plays after the tones already waiting, or is dropped if there are too many. */
void ar_hal_sound(int frequency_hz, int duration_ms);

/* ---------- microphone ---------- */

/* Off until asked. A voice is personal data: only the level leaves the driver,
 * and the samples are erased as soon as it is known. Whoever turns it on must
 * show that on the display. */
void ar_hal_microphone(bool on);
/* 0 to 100. 0 while off. */
int ar_hal_microphone_level(void);

/* ---------- memory card ---------- */

typedef enum {
    AR_CARD_UNKNOWN,     /* never checked */
    AR_CARD_CHECKING,
    AR_CARD_NONE,        /* no card answered */
    AR_CARD_UNREADABLE,  /* a card, but not one with a FAT file system */
    AR_CARD_OK,
} ar_card_state_t;

typedef struct {
    ar_card_state_t state;
    uint32_t total_mb;
    uint32_t free_mb;
} ar_card_t;

/* Only reads: never formats or writes. The card can be removed afterwards. */
void ar_hal_card_check(void);
void ar_hal_card(ar_card_t *card);

/* ---------- supply ---------- */

/* Voltage at the battery circuit, in thousandths of a volt, or 0 when unknown.
 * It is not a battery charge: see AR_PART_BATTERY. */
int ar_hal_supply_millivolts(void);

/* True while the cable feeds the device. The voltage then says nothing about
 * the battery. */
bool ar_hal_supply_cable(void);

/* ---------- Bluetooth ---------- */

typedef enum {
    AR_BLUETOOTH_OFF,
    AR_BLUETOOTH_STARTING,
    AR_BLUETOOTH_VISIBLE,    /* another device can find it */
    AR_BLUETOOTH_PAIRING,    /* waiting for ar_hal_bluetooth_confirm() */
    AR_BLUETOOTH_CONNECTED,  /* to a paired device, encrypted */
    AR_BLUETOOTH_STOPPING,
    AR_BLUETOOTH_UNAVAILABLE,
} ar_bluetooth_state_t;

/* Low Energy only, as a media remote control. It announces the product name
 * under a made-up address, which changes when the paired devices are forgotten.
 * Nothing works without pairing. */
#define AR_BLUETOOTH_NAME "Arrudeia"
void ar_hal_bluetooth_enable(bool on);
ar_bluetooth_state_t ar_hal_bluetooth(void);

/* New devices are refused unless allowed. Allow it only while the display can
 * show the code. Not allowing it any more also refuses the one in progress. */
void ar_hal_bluetooth_allow_pairing(bool allowed);
/* The six digits both devices must show, or -1 when not pairing. */
int ar_hal_bluetooth_code(void);
void ar_hal_bluetooth_confirm(bool same);
/* Number of paired devices, known once it is on. */
int ar_hal_bluetooth_paired(void);
/* Forgets all of them. Only while on. */
void ar_hal_bluetooth_forget(void);

typedef enum {
    AR_MEDIA_VOLUME_UP,
    AR_MEDIA_VOLUME_DOWN,
    AR_MEDIA_PLAY,  /* or pause */
    AR_MEDIA_NEXT,
    AR_MEDIA_PREVIOUS,
    AR_MEDIA_COUNT
} ar_media_t;

/* True when the connected device is listening to media keys. */
bool ar_hal_media_ready(void);
/* One press. False if it was not sent. */
bool ar_hal_media(ar_media_t key);
