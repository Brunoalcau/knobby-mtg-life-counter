#include "board_internal.h"

#include "ar_hal_devices.h"

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include <string.h>

/* A media remote control over HID. Everything useful needs an encrypted link
 * paired by comparing a code on both displays. Codes and addresses of other
 * devices never reach the log.
 *
 * The standard asks for a battery level too. It is left out: this board cannot
 * measure one, and an invented number would be shown to the person.
 *
 * Starting and stopping the stack block, so a short-lived task does it. */
#define TASK_STACK 4096
#define TASK_PRIORITY 3
#define APPEARANCE_HID 0x03C0
#define UNPAIRED_LIMIT_MS 40000  /* a stranger may not hold the only connection */
#define SPACE "bluetooth"
#define KEY_ADDRESS "address"
#define REPORT_ID 1

/* From NimBLE, which has no header for it. */
void ble_store_config_init(void);

static const char *TAG = "bluetooth";

static volatile ar_bluetooth_state_t state;
static volatile bool wanted;
static volatile bool forgetting;
static bool working;  /* the task exists; under the lock */
static bool active;   /* the stack runs; only that task uses it */

/* Written by the host task. */
static volatile uint16_t connection = BLE_HS_CONN_HANDLE_NONE;
static volatile bool encrypted;
static volatile bool listening;
static volatile int code = -1;
static volatile int paired;
static volatile bool pairing_allowed;
static uint8_t own_address[6];
static struct ble_npl_callout limit;

static void advertise(void);

/* ---------- services ---------- */

/* One bit for each ar_media_t, in the same order. */
static const uint8_t report_map[] = {
    0x05, 0x0C,        /* usage page: consumer */
    0x09, 0x01,        /* usage: consumer control */
    0xA1, 0x01,        /* collection: application */
    0x85, REPORT_ID,
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
    0x95, AR_MEDIA_COUNT,
    0x09, 0xE9,        /* volume up */
    0x09, 0xEA,        /* volume down */
    0x09, 0xCD,        /* play or pause */
    0x09, 0xB5,        /* next */
    0x09, 0xB6,        /* previous */
    0x81, 0x02,        /* input: the bits above */
    0x95, 8 - AR_MEDIA_COUNT,
    0x81, 0x03,        /* input: padding */
    0xC0,
};
static const uint8_t hid_information[] = {0x11, 0x01, 0x00, 0x02};  /* HID 1.11, connects by itself */
static const uint8_t report_reference[] = {REPORT_ID, 0x01};        /* an input report */
static const uint8_t no_keys[] = {0};
static const uint8_t product[] = {0x01, 0xE5, 0x02, 0x01, 0x00, 0x01, 0x00};  /* Espressif's id: we have none */

typedef struct {
    const uint8_t *bytes;
    uint16_t size;
} value_t;
#define VALUE(array) ((void *)&(const value_t){array, sizeof(array)})

static uint16_t report_handle;

static int on_read(uint16_t connection_handle, uint16_t attribute, struct ble_gatt_access_ctxt *context, void *arg)
{
    const value_t *value = arg;
    (void)connection_handle;
    (void)attribute;
    if (context->op != BLE_GATT_ACCESS_OP_READ_CHR && context->op != BLE_GATT_ACCESS_OP_READ_DSC) return 0;
    return os_mbuf_append(context->om, value->bytes, value->size) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

#define READ_PAIRED (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN)

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180A),  /* device information */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2A50), .access_cb = on_read, .arg = VALUE(product), .flags = BLE_GATT_CHR_F_READ},
            {0},
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x1812),  /* HID */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2A4A), .access_cb = on_read, .arg = VALUE(hid_information), .flags = READ_PAIRED},
            {.uuid = BLE_UUID16_DECLARE(0x2A4B), .access_cb = on_read, .arg = VALUE(report_map), .flags = READ_PAIRED},
            {.uuid = BLE_UUID16_DECLARE(0x2A4C), .access_cb = on_read,  /* control point: nothing to suspend */
             .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN},
            {.uuid = BLE_UUID16_DECLARE(0x2A4D), .access_cb = on_read, .arg = VALUE(no_keys), .val_handle = &report_handle,
             .flags = READ_PAIRED | BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC | BLE_GATT_CHR_F_NOTIFY_INDICATE_AUTHEN,
             .descriptors = (struct ble_gatt_dsc_def[]) {
                {.uuid = BLE_UUID16_DECLARE(0x2908), .access_cb = on_read, .arg = VALUE(report_reference),
                 .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC | BLE_ATT_F_READ_AUTHEN},
                {0},
             }},
            {0},
        },
    },
    {0},
};

/* ---------- connection ---------- */

static void drop(uint16_t handle)
{
    if (handle != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
}

static void on_limit(struct ble_npl_event *event)
{
    (void)event;
    if (!encrypted) drop(connection);
}

static void count_paired(void)
{
    int count = 0;
    if (ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC, &count) == 0) paired = count;
}

static void on_encryption(uint16_t handle, int status)
{
    struct ble_gap_conn_desc description;

    code = -1;
    if (ble_gap_conn_find(handle, &description) != 0 ||
        !description.sec_state.encrypted || !description.sec_state.authenticated) {
        ESP_LOGW(TAG, "not paired: %d", status);
        drop(handle);
        return;
    }
    if (status != 0) {
        /* A paired device protects the link by itself and may never answer our
         * request, which then fails after 30 s. The link is still protected. */
        ESP_LOGI(TAG, "still connected: %d", status);
        return;
    }
    ble_npl_callout_stop(&limit);
    encrypted = true;
    state = AR_BLUETOOTH_CONNECTED;
    count_paired();
    ESP_LOGI(TAG, "connected");
}

static int on_gap_event(struct ble_gap_event *event, void *arg)
{
    struct ble_gap_conn_desc description;
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            advertise();
            break;
        }
        connection = event->connect.conn_handle;
        ble_npl_callout_reset(&limit, ble_npl_time_ms_to_ticks32(UNPAIRED_LIMIT_MS));
        /* Makes the other device ask the person right away. */
        ble_gap_security_initiate(connection);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected: 0x%x", event->disconnect.reason);
        ble_npl_callout_stop(&limit);
        connection = BLE_HS_CONN_HANDLE_NONE;
        encrypted = false;
        listening = false;
        code = -1;
        advertise();
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        on_encryption(event->enc_change.conn_handle, event->enc_change.status);
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if (!pairing_allowed || event->passkey.params.action != BLE_SM_IOACT_NUMCMP) {
            ESP_LOGW(TAG, "pairing refused");
            drop(event->passkey.conn_handle);
            break;
        }
        code = (int)event->passkey.params.numcmp;
        state = AR_BLUETOOTH_PAIRING;
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        /* The other device forgot us. Replace the old keys, if the person is here. */
        if (!pairing_allowed) return BLE_GAP_REPEAT_PAIRING_IGNORE;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &description) != 0) return BLE_GAP_REPEAT_PAIRING_IGNORE;
        ble_store_util_delete_peer(&description.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == report_handle) listening = event->subscribe.cur_notify;
        break;
    default:
        break;
    }
    return 0;
}

static void advertise(void)
{
    static const ble_uuid16_t hid = BLE_UUID16_INIT(0x1812);
    const struct ble_gap_adv_params parameters = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    const struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids16 = &hid,
        .num_uuids16 = 1,
        .uuids16_is_complete = 1,
        .appearance = APPEARANCE_HID,
        .appearance_is_present = 1,
        .name = (const uint8_t *)AR_BLUETOOTH_NAME,
        .name_len = strlen(AR_BLUETOOTH_NAME),
        .name_is_complete = 1,
    };

    if (!wanted || forgetting) return;  /* being turned off */
    int error = ble_gap_adv_set_fields(&fields);
    if (error == 0) error = ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, NULL, BLE_HS_FOREVER, &parameters, on_gap_event, NULL);
    if (error == 0) {
        state = AR_BLUETOOTH_VISIBLE;
        ESP_LOGI(TAG, "visible");
        return;
    }
    ESP_LOGE(TAG, "not visible: %d", error);
    state = AR_BLUETOOTH_UNAVAILABLE;
}

static void on_sync(void)
{
    int error = ble_hs_id_set_rnd(own_address);

    if (error == 0) {
        count_paired();
        advertise();
        return;
    }
    ESP_LOGE(TAG, "no address: %d", error);
    state = AR_BLUETOOTH_UNAVAILABLE;
}

/* ---------- on and off ---------- */

/* Paired devices find this one by its address, so it is kept. It is not the
 * one from the factory, and forgetting the devices replaces it. */
static void load_address(bool replace)
{
    if (!replace && ar_hal_store_read_data(SPACE, KEY_ADDRESS, own_address, sizeof(own_address)) == sizeof(own_address)) return;
    esp_fill_random(own_address, sizeof(own_address));
    own_address[5] |= 0xC0;  /* marks a static random address */
    if (!ar_hal_store_write_data(SPACE, KEY_ADDRESS, own_address, sizeof(own_address))) ESP_LOGE(TAG, "address not saved");
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();  /* returns after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

static bool turn_on(void)
{
    state = AR_BLUETOOTH_STARTING;
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Bluetooth did not start: %s", esp_err_to_name(err));
        return false;
    }
    load_address(false);
    ble_npl_callout_init(&limit, nimble_port_get_dflt_eventq(), on_limit, NULL);

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;  /* full: replaces the oldest */
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_YESNO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    int error = ble_gatts_count_cfg(services);
    if (error == 0) error = ble_gatts_add_svcs(services);
    if (error == 0) error = ble_svc_gap_device_name_set(AR_BLUETOOTH_NAME);
    if (error == 0) error = ble_svc_gap_device_appearance_set(APPEARANCE_HID);
    if (error != 0) {
        ESP_LOGE(TAG, "no services: %d", error);
        ble_npl_callout_deinit(&limit);
        nimble_port_deinit();
        return false;
    }
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
    return true;
}

static bool turn_off(void)
{
    state = AR_BLUETOOTH_STOPPING;
    if (nimble_port_stop() != 0) {
        ESP_LOGE(TAG, "Bluetooth did not stop");
        return false;
    }
    ble_npl_callout_stop(&limit);
    ble_npl_callout_deinit(&limit);
    if (nimble_port_deinit() != ESP_OK) {
        ESP_LOGE(TAG, "Bluetooth did not stop");
        return false;
    }
    connection = BLE_HS_CONN_HANDLE_NONE;
    encrypted = false;
    listening = false;
    code = -1;
    state = AR_BLUETOOTH_OFF;
    ESP_LOGI(TAG, "off");
    return true;
}

static void forget_all(void)
{
    if (ble_store_clear() != 0) ESP_LOGE(TAG, "paired devices not forgotten");
    load_address(true);
    count_paired();
}

static void bluetooth_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* Forgetting restarts it, to use the new address. */
        bool forget = forgetting && active;
        bool target = wanted && !forget;
        if (forget) forget_all();
        if (target != active) {
            bool ok = target ? turn_on() : turn_off();
            board_part_started(AR_PART_BLUETOOTH, ok);
            if (ok) {
                active = target;
            } else {
                wanted = active;
                state = AR_BLUETOOTH_UNAVAILABLE;
            }
        }
        if (forget) forgetting = false;
        ar_hal_lock();
        bool done = wanted == active && !forgetting;
        if (done) working = false;
        ar_hal_unlock();
        if (done) vTaskDelete(NULL);
    }
}

static void work(void)
{
    ar_hal_lock();
    bool create = !working;
    working = true;
    ar_hal_unlock();
    if (!create) return;
    if (xTaskCreatePinnedToCore(bluetooth_task, "bluetooth", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) == pdPASS) return;
    ESP_LOGE(TAG, "no memory for the Bluetooth task");
    working = false;
    wanted = active;
    forgetting = false;
}

void ar_hal_bluetooth_enable(bool on)
{
    ar_hal_lock();
    wanted = on;
    ar_hal_unlock();
    work();
}

void ar_hal_bluetooth_forget(void)
{
    if (!active) return;
    ar_hal_lock();
    forgetting = true;
    ar_hal_unlock();
    work();
}

ar_bluetooth_state_t ar_hal_bluetooth(void)
{
    return state;
}

int ar_hal_bluetooth_paired(void)
{
    return paired;
}

/* ---------- pairing ---------- */

int ar_hal_bluetooth_code(void)
{
    return code;
}

void ar_hal_bluetooth_confirm(bool same)
{
    struct ble_sm_io answer = {.action = BLE_SM_IOACT_NUMCMP, .numcmp_accept = same};
    uint16_t handle = connection;

    if (code < 0) return;
    code = -1;
    state = AR_BLUETOOTH_VISIBLE;  /* until the encryption is ready */
    if (ble_sm_inject_io(handle, &answer) != 0) drop(handle);
}

void ar_hal_bluetooth_allow_pairing(bool allowed)
{
    pairing_allowed = allowed;
    if (!allowed) ar_hal_bluetooth_confirm(false);
}

/* ---------- media keys ---------- */

bool ar_hal_media_ready(void)
{
    return encrypted && listening;
}

bool ar_hal_media(ar_media_t key)
{
    const uint8_t pressed = (uint8_t)(1u << key);
    uint16_t handle = connection;

    if (!ar_hal_media_ready() || key >= AR_MEDIA_COUNT) return false;
    /* Both at once, so a press is never sent without memory for its release. */
    struct os_mbuf *press = ble_hs_mbuf_from_flat(&pressed, 1);
    struct os_mbuf *release = ble_hs_mbuf_from_flat(no_keys, 1);
    if (press == NULL || release == NULL) {
        os_mbuf_free_chain(press);
        os_mbuf_free_chain(release);
        return false;
    }
    if (ble_gatts_notify_custom(handle, report_handle, press) != 0) {
        os_mbuf_free_chain(release);
        return false;
    }
    if (ble_gatts_notify_custom(handle, report_handle, release) == 0) return true;
    /* The other device would keep the key down for ever. */
    ESP_LOGE(TAG, "key release not sent");
    drop(handle);
    return false;
}
