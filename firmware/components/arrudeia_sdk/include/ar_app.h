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

typedef struct {
    const char *id;        /* unique and permanent, e.g. "com.arrudeia.demo" */
    const char *name;      /* shown to people */
    const char *version;
    const char *icon;      /* AR_ICON_*; NULL shows the first letter of name */
    uint32_t color;        /* 0xRRGGBB */
    uint32_t permissions;  /* AR_PERMISSION_* */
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

/* ---------- for the system ---------- */

#define AR_APPS_MAX 18

/* app must stay valid forever. Returns false for an incomplete manifest, a
 * repeated id, another SDK version or a full registry. */
bool ar_app_register(const ar_app_t *app);
int ar_app_count(void);
const ar_app_t *ar_app_at(int index);
bool ar_app_open(const ar_app_t *app);
