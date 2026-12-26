#include "sim_board.h"
#include "ar_hal_update.h"

#include <string.h>

/* A made-up server. Each step takes as long as sim_now_ms says. */
#define CHECK_MS 800
#define DOWNLOAD_MS 4000

bool sim_update_supported = true;
const char *sim_update_offer = "0.2.0";
int sim_update_failure = -1;
int sim_restarts;

static ar_update_status_t status = {.state = AR_UPDATE_IDLE};
static uint32_t started_ms;

static bool busy(void) { return status.state == AR_UPDATE_CHECKING || status.state == AR_UPDATE_DOWNLOADING; }

static void begin(ar_update_state_t state)
{
    if (!sim_update_supported || busy() || status.state == AR_UPDATE_READY) return;
    status.state = state;
    status.percent = 0;
    started_ms = sim_now_ms;
}

static void finish(ar_update_state_t state)
{
    status.state = sim_update_failure >= 0 ? AR_UPDATE_FAILED : state;
    if (sim_update_failure >= 0) status.failure = (ar_update_failure_t)sim_update_failure;
}

void ar_hal_update_status(ar_update_status_t *out)
{
    uint32_t elapsed = sim_now_ms - started_ms;

    if (status.state == AR_UPDATE_CHECKING && elapsed >= CHECK_MS) {
        strcpy(status.version, sim_update_offer != NULL ? sim_update_offer : "");
        finish(sim_update_offer != NULL ? AR_UPDATE_AVAILABLE : AR_UPDATE_NONE);
    }
    if (status.state == AR_UPDATE_DOWNLOADING) {
        status.percent = (int)(elapsed * 100 / DOWNLOAD_MS);
        if (elapsed >= DOWNLOAD_MS) finish(AR_UPDATE_READY);
    }
    *out = status;
    if (!sim_update_supported) out->state = AR_UPDATE_UNAVAILABLE;
}

void ar_hal_update_check(void) { begin(AR_UPDATE_CHECKING); }
void ar_hal_update_download(void) { begin(AR_UPDATE_DOWNLOADING); }
void ar_hal_update_cancel(void) { if (status.state == AR_UPDATE_DOWNLOADING) status.state = AR_UPDATE_AVAILABLE; }

void ar_hal_restart_now(void)
{
    sim_restarts++;
    status = (ar_update_status_t){.state = AR_UPDATE_IDLE};
}
