#include "sim_board.h"

#include "ar_hal_wifi.h"

#include <string.h>

/* Made-up networks. Each step takes as long as sim_now_ms says. */
#define START_MS 400
#define SCAN_MS 1500
#define LINK_MS 1200

static const ar_wifi_network_t nearby[] = {
    {"Casa da Roda", -48, true},
    {"Oficina 2.4G", -61, true},
    {"Praça Livre", -70, false},
    {"Vizinho do 302 com nome comprido", -83, true},
};
#define NEARBY_COUNT ((int)(sizeof(nearby) / sizeof(nearby[0])))

static ar_wifi_status_t status;
static ar_wifi_report_t report;
static uint32_t step_started_ms;
static uint32_t scan_started_ms;
static int found;
static bool password_ok;
static char saved_ssid[AR_WIFI_SSID_SIZE];

static bool passed(uint32_t since_ms, uint32_t duration_ms)
{
    return sim_now_ms - since_ms >= duration_ms;
}

static void begin(ar_wifi_state_t state, const char *ssid)
{
    status.state = state;
    if (state == AR_WIFI_CONNECTING) report.attempts++;
    status.address[0] = '\0';
    if (ssid != status.ssid) strcpy(status.ssid, ssid);
    step_started_ms = sim_now_ms;
}

static void finish_link(void)
{
    if (!password_ok) {
        status.state = AR_WIFI_WRONG_PASSWORD;
        report.failure = AR_WIFI_FAILURE_PASSWORD;
        report.code = 15;
        report.rssi = -48;
        return;
    }
    status.state = AR_WIFI_CONNECTED;
    report.connections++;
    strcpy(status.address, "192.168.0.42");
}

void ar_hal_wifi_status(ar_wifi_status_t *out)
{
    if (status.state == AR_WIFI_STARTING && passed(step_started_ms, START_MS)) {
        begin(saved_ssid[0] != '\0' ? AR_WIFI_CONNECTING : AR_WIFI_IDLE, saved_ssid);
    }
    if (status.state == AR_WIFI_CONNECTING && passed(step_started_ms, LINK_MS)) finish_link();
    if (status.scanning && passed(scan_started_ms, SCAN_MS)) {
        status.scanning = false;
        found = NEARBY_COUNT;
    }
    status.saved = saved_ssid[0] != '\0';
    *out = status;
}

void ar_hal_wifi_report(ar_wifi_report_t *out) { *out = report; }

void ar_hal_wifi_enable(bool on)
{
    if (on == (status.state != AR_WIFI_OFF)) return;
    status.scanning = false;
    found = 0;
    begin(on ? AR_WIFI_STARTING : AR_WIFI_OFF, "");
}

void ar_hal_wifi_scan(void)
{
    status.scanning = true;
    scan_started_ms = sim_now_ms;
}

int ar_hal_wifi_networks(ar_wifi_network_t *networks, int maximum)
{
    int count = found < maximum ? found : maximum;
    memcpy(networks, nearby, (size_t)count * sizeof(*networks));
    return count;
}

void ar_hal_wifi_connect(const char *ssid, const char *password)
{
    bool secured = true;

    for (int i = 0; i < NEARBY_COUNT; i++) {
        if (strcmp(nearby[i].ssid, ssid) == 0) secured = nearby[i].secured;
    }
    password_ok = !secured || strcmp(password, SIM_WIFI_PASSWORD) == 0;
    strcpy(saved_ssid, ssid);
    begin(AR_WIFI_CONNECTING, ssid);
}

void ar_hal_wifi_forget(void)
{
    saved_ssid[0] = '\0';
    begin(AR_WIFI_IDLE, "");
}
