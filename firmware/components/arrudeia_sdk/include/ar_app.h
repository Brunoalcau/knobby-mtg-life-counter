#pragma once

#include "ar_ui.h"
#include "lvgl.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Arrudeia SDK: everything an app may use.
 *
 * Apps are compiled into the firmware. Permissions are a cooperative policy
 * checked by the calls below; there is no memory isolation between apps.
 * All callbacks run in the UI task and must not block. */

#define AR_SDK_VERSION 1

#define AR_PERMISSION_STORAGE (1u << 0)
#define AR_PERMISSION_MEDIA   (1u << 1)
#define AR_PERMISSION_ROOM    (1u << 2)
#define AR_PERMISSION_NETWORK (1u << 3)

/* Parts that not every device has. Apps can use touch, knob, storage, motion,
 * speaker and Bluetooth (media keys) so far; the others have no calls yet. */
#define AR_HARDWARE_TOUCH       (1u << 0)
#define AR_HARDWARE_KNOB        (1u << 1)
#define AR_HARDWARE_KNOB_BUTTON (1u << 2)
#define AR_HARDWARE_STORAGE     (1u << 3)
#define AR_HARDWARE_WIFI        (1u << 4)
#define AR_HARDWARE_BLUETOOTH   (1u << 5)
#define AR_HARDWARE_HAPTICS     (1u << 6)
#define AR_HARDWARE_BATTERY     (1u << 7)
#define AR_HARDWARE_MOTION      (1u << 8)
#define AR_HARDWARE_SPEAKER     (1u << 9)
#define AR_HARDWARE_MICROPHONE  (1u << 10)
#define AR_HARDWARE_SD_CARD     (1u << 11)

typedef struct {
    const char *id;        /* unique and permanent, e.g. "com.arrudeia.demo" */
    const char *name;      /* shown to people */
    const char *version;
    const char *icon;      /* AR_ICON_*; NULL shows the first letter of name */
    uint32_t color;        /* 0xRRGGBB */
    uint32_t permissions;  /* AR_PERMISSION_* */
    uint32_t hardware;     /* AR_HARDWARE_* the app cannot work without; if one
                            * is missing, the system says so instead of opening */
    int sdk_version;       /* AR_SDK_VERSION the app was written for */
} ar_app_manifest_t;

typedef struct ar_app_context ar_app_context_t;

/* Order: create, start, (pause, resume)*, pause, stop, destroy.
 * Only create is required. */
typedef struct {
    ar_app_manifest_t manifest;
    size_t data_size;  /* zeroed memory, available from create to destroy */
    /* Build the screen. Return false if the app cannot run; only the memory
     * and widgets are cleaned up then, no other callback is called. */
    bool (*create)(ar_app_context_t *app);
    void (*start)(ar_app_context_t *app);
    void (*pause)(ar_app_context_t *app);
    void (*resume)(ar_app_context_t *app);
    void (*stop)(ar_app_context_t *app);
    void (*destroy)(ar_app_context_t *app);
    /* detents: positive is clockwise. */
    void (*knob)(ar_app_context_t *app, int detents);
} ar_app_t;

/* ---------- for apps ---------- */

/* Parent of every widget of the app. Deleted by the system. */
lv_obj_t *ar_app_root(ar_app_context_t *app);
void *ar_app_data(ar_app_context_t *app);

/* True if this device has all of these AR_HARDWARE_*, working. For what the app
 * can do without. */
bool ar_app_has(uint32_t hardware);

/* How the device is held, in thousandths of gravity: lying flat with the
 * display up, z is about 1000. False when there is no reading. */
bool ar_app_motion(int *x, int *y, int *z);

/* A tone at the volume the person chose. Returns at once. */
void ar_app_sound(int frequency_hz, int duration_ms);

/* Seconds since 1970, UTC, or 0 while the device does not know the time. It
 * learns it from the network, or from whoever sets it, and may forget it when
 * it is turned off. */
int64_t ar_app_time(void);
void ar_app_set_time(int64_t utc);

/* A number from 0 to count - 1, all equally likely. For games, not for secrets.
 * 0 when count is less than 1. */
int ar_app_random(int count);

/* Controls the music of the phone or computer paired by Bluetooth. Needs
 * AR_PERMISSION_MEDIA. False if the key was not sent. */
typedef enum {
    AR_APP_MEDIA_VOLUME_UP,
    AR_APP_MEDIA_VOLUME_DOWN,
    AR_APP_MEDIA_PLAY,  /* or pause */
    AR_APP_MEDIA_NEXT,
    AR_APP_MEDIA_PREVIOUS,
} ar_app_media_t;
bool ar_app_media(ar_app_context_t *app, ar_app_media_t key);
/* True when there is a paired device listening. */
bool ar_app_media_ready(void);

/* A room: a private link with up to AR_APP_ROOM_GUESTS_MAX other devices that
 * are close by. One opens it and shows the code; the others join with it. Needs
 * AR_PERMISSION_ROOM. The room ends when the app closes.
 *
 * Whoever is in the room can send anything: check every message. If it carries
 * personal data, tell the person before, and do not keep what others sent. */
#define AR_APP_ROOM_CODE_DIGITS 8
#define AR_APP_ROOM_GUESTS_MAX 3
#define AR_APP_ROOM_MESSAGE_MAX 240

typedef enum {
    AR_APP_ROOM_OFF,
    AR_APP_ROOM_OPENING,
    AR_APP_ROOM_OPEN,
    AR_APP_ROOM_JOINING,
    AR_APP_ROOM_JOINED,
    AR_APP_ROOM_LOST,        /* was in; tries again by itself */
    AR_APP_ROOM_NOT_FOUND,
    AR_APP_ROOM_WRONG_CODE,
    AR_APP_ROOM_FULL,
    AR_APP_ROOM_FAILED,
} ar_app_room_state_t;

typedef struct {
    ar_app_room_state_t state;
    char code[AR_APP_ROOM_CODE_DIGITS + 1];  /* of the room this device opened */
    /* One per guest of the room this device opened. 0: nobody. A new number
     * means that someone arrived there, even if it is who was there before. */
    uint16_t visit[AR_APP_ROOM_GUESTS_MAX];
} ar_app_room_t;

/* False when this device cannot do it, or without the permission. */
bool ar_app_room_available(ar_app_context_t *app);
void ar_app_room_open(ar_app_context_t *app);
void ar_app_room_join(ar_app_context_t *app, const char *code);
void ar_app_room_close(ar_app_context_t *app);
void ar_app_room_status(ar_app_context_t *app, ar_app_room_t *room);
/* place: which guest; a guest uses 0, for the host. */
bool ar_app_room_send(ar_app_context_t *app, int place, const void *message, size_t size);
/* Size of the next message, or 0. message holds AR_APP_ROOM_MESSAGE_MAX bytes. */
size_t ar_app_room_receive(ar_app_context_t *app, int *place, void *message);

/* True when the Wi-Fi is connected. Needs AR_PERMISSION_NETWORK. */
bool ar_app_online(ar_app_context_t *app);

/* One HTTP request at a time. None of these waits for the network.
 * Needs AR_PERMISSION_NETWORK. The address must start with http:// or https://.
 * bearer is the token only; empty sends no Authorization header.
 * The token, the address and the bodies must never be put in a log. */
#define AR_APP_HTTP_URL_MAX 96
#define AR_APP_HTTP_AUTH_MAX 256
#define AR_APP_HTTP_BODY_MAX 160
#define AR_APP_HTTP_RESPONSE_MAX 1536

typedef enum {
    AR_APP_HTTP_GET,
    AR_APP_HTTP_POST,
} ar_app_http_method_t;

typedef enum {
    AR_APP_HTTP_IDLE,
    AR_APP_HTTP_BUSY,
    AR_APP_HTTP_DONE,
    AR_APP_HTTP_FAILED,
} ar_app_http_state_t;

typedef struct {
    ar_app_http_state_t state;
    int status;
    size_t size;
} ar_app_http_result_t;

bool ar_app_http_start(ar_app_context_t *app, ar_app_http_method_t method, const char *url,
                       const char *bearer, const char *body);
void ar_app_http_result(ar_app_context_t *app, ar_app_http_result_t *result);
size_t ar_app_http_read(ar_app_context_t *app, void *data, size_t capacity);
void ar_app_http_clear(ar_app_context_t *app);

/* Closes the app. */
void ar_app_exit(ar_app_context_t *app);

/* Stops while the app is paused and is deleted with it. Returns false when
 * the app already has AR_APP_TIMERS_MAX timers. */
#define AR_APP_TIMERS_MAX 4
bool ar_app_every(ar_app_context_t *app, uint32_t period_ms, void (*callback)(ar_app_context_t *app));

/* Private to each app and kept after power off. Keys have at most 15
 * characters. Needs AR_PERMISSION_STORAGE. A sudden power cut can lose the
 * last two seconds of changes. */
int32_t ar_app_load(ar_app_context_t *app, const char *key, int32_t fallback);
bool ar_app_save(ar_app_context_t *app, const char *key, int32_t value);
/* The same for values that must change together: a power cut leaves all the old
 * ones or all the new ones. Up to AR_APP_DATA_MAX bytes. load returns how many
 * were saved, or 0 when there is nothing or it does not fit in capacity. */
#define AR_APP_DATA_MAX 256
size_t ar_app_load_data(ar_app_context_t *app, const char *key, void *data, size_t capacity);
bool ar_app_save_data(ar_app_context_t *app, const char *key, const void *data, size_t size);

/* ---------- for the system ---------- */

#define AR_APPS_MAX 18

/* app must stay valid forever. Returns false for an incomplete manifest, a
 * repeated id, unknown hardware, another SDK version or a full registry. */
bool ar_app_register(const ar_app_t *app);
int ar_app_count(void);
const ar_app_t *ar_app_at(int index);
bool ar_app_open(const ar_app_t *app);
