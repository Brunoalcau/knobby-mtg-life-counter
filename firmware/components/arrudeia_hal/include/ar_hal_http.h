#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One HTTP request at a time. None of these calls waits for the network: start
 * asks, and the answer shows up later in the result. UI task only.
 *
 * The address, the token and the bodies must never reach the log. Only http
 * and https addresses are accepted. */

#define AR_HTTP_URL_MAX 96
#define AR_HTTP_AUTH_MAX 256
#define AR_HTTP_BODY_MAX 160
#define AR_HTTP_RESPONSE_MAX 1536

typedef enum {
    AR_HTTP_GET,
    AR_HTTP_POST,
} ar_http_method_t;

typedef enum {
    AR_HTTP_IDLE,
    AR_HTTP_BUSY,
    AR_HTTP_DONE,
    AR_HTTP_FAILED,
} ar_http_state_t;

typedef struct {
    ar_http_state_t state;
    int status;   /* HTTP status, or 0 when the server was not reached */
    size_t size;  /* bytes of the body kept */
} ar_http_result_t;

/* bearer is the token only, without "Bearer ". Empty: no Authorization header.
 * body is for POST; NULL or empty for GET. Copies every string.
 * False when a request is already running, or a string does not fit. */
bool ar_hal_http_start(ar_http_method_t method, const char *url, const char *bearer, const char *body);

void ar_hal_http_result(ar_http_result_t *result);

/* Copies the body. Returns how many bytes, or 0. */
size_t ar_hal_http_read(void *data, size_t capacity);

/* Drops the last answer. A request still running is left to finish, then
 * thrown away. */
void ar_hal_http_clear(void);
