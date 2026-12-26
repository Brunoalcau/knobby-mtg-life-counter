#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Wi-Fi as the platform sees it. Each board, and the simulator, implements
 * every function below. None of them blocks: they ask, and the answer shows up
 * later in the status. The radio is off until ar_hal_wifi_enable(true).
 *
 * One network is remembered, from the moment it is chosen, and tried again by
 * itself until it works or is forgotten. Network names and
 * passwords must never reach the log. */

#define AR_WIFI_SSID_SIZE 33      /* with the final zero */
#define AR_WIFI_PASSWORD_MIN 8
#define AR_WIFI_PASSWORD_MAX 63
#define AR_WIFI_NETWORKS_MAX 20

typedef enum {
    AR_WIFI_OFF,
    AR_WIFI_STARTING,
    AR_WIFI_IDLE,            /* on, with no network to connect to */
    AR_WIFI_CONNECTING,
    AR_WIFI_CONNECTED,
    AR_WIFI_RETRYING,        /* remembered network lost; tries again by itself */
    AR_WIFI_WRONG_PASSWORD,
    AR_WIFI_FAILED,
    AR_WIFI_UNAVAILABLE,     /* the radio did not start */
} ar_wifi_state_t;

typedef struct {
    ar_wifi_state_t state;
    bool scanning;
    bool saved;                    /* a network is remembered */
    char ssid[AR_WIFI_SSID_SIZE];  /* what state is about; may be empty */
    char address[16];              /* IPv4, only when connected */
} ar_wifi_status_t;

typedef struct {
    char ssid[AR_WIFI_SSID_SIZE];
    int8_t rssi;    /* dBm */
    bool secured;
} ar_wifi_network_t;

typedef enum {
    AR_WIFI_FAILURE_NONE,
    AR_WIFI_FAILURE_NO_ANSWER,   /* the router did not reply */
    AR_WIFI_FAILURE_PASSWORD,
    AR_WIFI_FAILURE_NOT_FOUND,
    AR_WIFI_FAILURE_NO_ADDRESS,
    AR_WIFI_FAILURE_OTHER,
} ar_wifi_failure_t;

/* For diagnosis, since the start. */
typedef struct {
    uint32_t attempts;
    uint32_t connections;
    ar_wifi_failure_t failure;  /* the last one */
    int code;                   /* driver code of that failure, or 0 */
    int rssi;                   /* dBm at that failure, or 0 */
} ar_wifi_report_t;

void ar_hal_wifi_report(ar_wifi_report_t *report);

void ar_hal_wifi_enable(bool on);
void ar_hal_wifi_status(ar_wifi_status_t *status);

/* status.scanning is true until the new list is ready. */
void ar_hal_wifi_scan(void);

/* Last scan, strongest first and without repeated names. Hidden networks and
 * the kinds this platform cannot join are left out. Returns how many. */
int ar_hal_wifi_networks(ar_wifi_network_t *networks, int maximum);

/* password is empty for an open network. Both are copied. */
void ar_hal_wifi_connect(const char *ssid, const char *password);

/* Disconnects and erases the remembered network. */
void ar_hal_wifi_forget(void);
