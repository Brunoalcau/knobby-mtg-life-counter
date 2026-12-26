#pragma once

#include <stdbool.h>
#include <stdint.h>

/* System updates over Wi-Fi. Each board, and the simulator, implements every
 * function below. None of them blocks: the answer shows up in the status.
 *
 * Nothing is looked for or downloaded unless the person asks. An update is
 * written beside the running version, which stays as it was until the new one
 * is complete and its signature was checked. */

#define AR_UPDATE_VERSION_SIZE 32

typedef enum {
    AR_UPDATE_UNAVAILABLE,  /* this build has no server or cannot check signatures */
    AR_UPDATE_IDLE,
    AR_UPDATE_CHECKING,
    AR_UPDATE_NONE,         /* nothing newer than the running version */
    AR_UPDATE_AVAILABLE,
    AR_UPDATE_DOWNLOADING,
    AR_UPDATE_READY,        /* runs from the next start on */
    AR_UPDATE_FAILED,
} ar_update_state_t;

typedef enum {
    AR_UPDATE_FAILURE_CONNECTION,
    AR_UPDATE_FAILURE_REFUSED,  /* damaged, for another device or not signed by us */
    AR_UPDATE_FAILURE_OTHER,
} ar_update_failure_t;

typedef struct {
    ar_update_state_t state;
    ar_update_failure_t failure;           /* only when it failed */
    int percent;                           /* only while downloading */
    char version[AR_UPDATE_VERSION_SIZE];  /* the new one, once known */
} ar_update_status_t;

void ar_hal_update_status(ar_update_status_t *status);
/* Ignored while another request is running, and once an update is ready. */
void ar_hal_update_check(void);
void ar_hal_update_download(void);
void ar_hal_update_cancel(void);

/* Restarts the device. Save everything first. */
void ar_hal_restart_now(void);
