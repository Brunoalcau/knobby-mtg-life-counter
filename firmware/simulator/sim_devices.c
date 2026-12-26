#include "sim_board.h"
#include "ar_hal_devices.h"

/* Made-up parts. Each step takes as long as sim_now_ms says. */
#define CARD_MS 600
#define BLUETOOTH_MS 500

ar_motion_t sim_motion = {0, 0, 1000};
int sim_vibrations[2];
int sim_volume;
bool sim_cable = true;
int sim_sounds;
bool sim_microphone;
ar_card_state_t sim_card = AR_CARD_OK;

static bool card_checked;
static uint32_t card_started_ms;
static ar_bluetooth_state_t bluetooth;
static uint32_t bluetooth_started_ms;
static bool pairing_allowed;
static int pairing_code = -1;
static int paired;
int sim_media_presses[AR_MEDIA_COUNT];

bool ar_hal_motion(ar_motion_t *motion)
{
    if (sim_parts[AR_PART_MOTION] != AR_PART_READY) return false;
    *motion = sim_motion;
    return true;
}

void ar_hal_vibrate(ar_vibration_t vibration) { sim_vibrations[vibration]++; }
void ar_hal_sound_volume(uint8_t percent) { sim_volume = percent; }
void ar_hal_sound(int frequency_hz, int duration_ms) { (void)frequency_hz; (void)duration_ms; sim_sounds++; }
void ar_hal_microphone(bool on) { sim_microphone = on; }
int ar_hal_microphone_level(void) { return sim_microphone ? 30 + (int)(sim_now_ms / 60 % 40) : 0; }
int ar_hal_supply_millivolts(void) { return sim_parts[AR_PART_BATTERY] == AR_PART_ABSENT ? 0 : sim_cable ? 5450 : 3920; }
bool ar_hal_supply_cable(void) { return sim_parts[AR_PART_BATTERY] != AR_PART_ABSENT && sim_cable; }

void ar_hal_card_check(void)
{
    card_checked = true;
    card_started_ms = sim_now_ms;
}

void ar_hal_card(ar_card_t *card)
{
    *card = (ar_card_t){0};
    if (!card_checked) return;
    card->state = sim_now_ms - card_started_ms < CARD_MS ? AR_CARD_CHECKING : sim_card;
    if (card->state == AR_CARD_OK) {
        card->total_mb = 30436;
        card->free_mb = 28110;
    }
}

void ar_hal_bluetooth_enable(bool on)
{
    bluetooth = on ? AR_BLUETOOTH_STARTING : AR_BLUETOOTH_STOPPING;
    bluetooth_started_ms = sim_now_ms;
    pairing_code = -1;
}

ar_bluetooth_state_t ar_hal_bluetooth(void)
{
    if (sim_now_ms - bluetooth_started_ms >= BLUETOOTH_MS) {
        if (bluetooth == AR_BLUETOOTH_STARTING) bluetooth = AR_BLUETOOTH_VISIBLE;
        if (bluetooth == AR_BLUETOOTH_STOPPING) bluetooth = AR_BLUETOOTH_OFF;
    }
    return bluetooth;
}

void sim_pair_request(int code)
{
    if (!pairing_allowed || ar_hal_bluetooth() != AR_BLUETOOTH_VISIBLE) return;
    bluetooth = AR_BLUETOOTH_PAIRING;
    pairing_code = code;
}

void sim_bluetooth_drop(void)
{
    if (bluetooth == AR_BLUETOOTH_CONNECTED) bluetooth = AR_BLUETOOTH_VISIBLE;
}

void ar_hal_bluetooth_allow_pairing(bool allowed)
{
    pairing_allowed = allowed;
    if (!allowed) ar_hal_bluetooth_confirm(false);
}

int ar_hal_bluetooth_code(void) { return pairing_code; }

void ar_hal_bluetooth_confirm(bool same)
{
    if (bluetooth != AR_BLUETOOTH_PAIRING) return;
    bluetooth = same ? AR_BLUETOOTH_CONNECTED : AR_BLUETOOTH_VISIBLE;
    if (same) paired = 1;
    pairing_code = -1;
}

int ar_hal_bluetooth_paired(void) { return paired; }

void ar_hal_bluetooth_forget(void)
{
    paired = 0;
    ar_hal_bluetooth_enable(true);
}

bool ar_hal_media_ready(void) { return bluetooth == AR_BLUETOOTH_CONNECTED; }

bool ar_hal_media(ar_media_t key)
{
    if (!ar_hal_media_ready()) return false;
    sim_media_presses[key]++;
    return true;
}
