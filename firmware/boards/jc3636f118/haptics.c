#include "board_internal.h"

#include "ar_hal_devices.h"

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* DRV2605L with a linear motor, on the touch bus. Source: the schematic, see
 * docs/audit/HARDWARE_VALIDATION.md. Voltages stay at the chip's defaults
 * (1.6 V, 3 V at most), because the motor's own rating is not known. */
#define ADDRESS 0x5A
#define REG_STATUS 0x00
#define STATUS_ID(status) ((status) >> 5)
#define ID_DRV2605L 7
#define STATUS_FAILED 0x08
#define REG_MODE 0x01
#define MODE_EFFECTS 0x00
#define MODE_LEVEL 0x05
#define MODE_DIAGNOSIS 0x06
#define MODE_CALIBRATION 0x07
#define REG_LEVEL 0x02
#define LEVEL_FULL 0x7F
#define REG_LIBRARY 0x03
#define LIBRARY_LINEAR 6
#define REG_SEQUENCE 0x04
#define REG_GO 0x0C
#define REG_FEEDBACK 0x1A
#define FEEDBACK_LINEAR 0xB6     /* the default, for a linear motor */
#define REG_CONTROL3 0x1D
#define CONTROL3_FOLLOW 0x80     /* finds the motor's own frequency */
#define CONTROL3_FIXED 0x81      /* uses REG_PERIOD instead */
#define REG_PERIOD 0x20          /* in steps of 98.46 us */
#define PERIOD_FIRST 40          /* 254 Hz */
#define PERIOD_LAST 68           /* 149 Hz */
#define PERIOD_MS 100
#define EFFECT_TICK 24           /* sharp tick, full strength */
#define EFFECT_LONG 15           /* 750 ms alert, full strength */
#define TIMEOUT_MS 5
#define ROUTINE_POLLS 40
#define ROUTINE_POLL_MS 50
#define TASK_STACK 4096
#define TASK_PRIORITY 2

static const char *TAG = "haptics";

static i2c_master_dev_handle_t chip;
static volatile bool ready;
static volatile bool sweeping;
static bool calibrated;

static esp_err_t read_register(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(chip, &reg, 1, value, 1, TIMEOUT_MS);
}

static esp_err_t write_register(uint8_t reg, uint8_t value)
{
    const uint8_t message[] = {reg, value};
    return i2c_master_transmit(chip, message, sizeof(message), TIMEOUT_MS);
}

/* Runs one of the chip's own routines, which move the motor for a moment. */
static esp_err_t run_routine(uint8_t mode, const char *name, bool *passed)
{
    uint8_t running = 1;
    uint8_t status;

    ESP_RETURN_ON_ERROR(write_register(REG_MODE, mode), TAG, "mode");
    ESP_RETURN_ON_ERROR(write_register(REG_GO, 1), TAG, "go");
    for (int i = 0; i < ROUTINE_POLLS && (running & 1) != 0; i++) {
        vTaskDelay(pdMS_TO_TICKS(ROUTINE_POLL_MS));
        ESP_RETURN_ON_ERROR(read_register(REG_GO, &running), TAG, "go");
    }
    ESP_RETURN_ON_ERROR(read_register(REG_STATUS, &status), TAG, "status");
    *passed = (running & 1) == 0 && (status & STATUS_FAILED) == 0;
    ESP_LOGI(TAG, "%s: %s (status 0x%02x)", name, *passed ? "passed" : "failed", status);
    return ESP_OK;
}

static esp_err_t prepare(void)
{
    bool connected;

    ESP_RETURN_ON_ERROR(write_register(REG_FEEDBACK, FEEDBACK_LINEAR), TAG, "feedback");
    ESP_RETURN_ON_ERROR(write_register(REG_CONTROL3, CONTROL3_FOLLOW), TAG, "control3");
    ESP_RETURN_ON_ERROR(run_routine(MODE_DIAGNOSIS, "diagnosis", &connected), TAG, "diagnosis");
    ESP_RETURN_ON_ERROR(run_routine(MODE_CALIBRATION, "calibration", &calibrated), TAG, "calibration");
    if (!calibrated) ESP_RETURN_ON_ERROR(write_register(REG_CONTROL3, CONTROL3_FIXED), TAG, "control3");
    ESP_RETURN_ON_ERROR(write_register(REG_LIBRARY, LIBRARY_LINEAR), TAG, "library");
    ESP_RETURN_ON_ERROR(write_register(REG_SEQUENCE + 1, 0), TAG, "sequence");
    return write_register(REG_MODE, MODE_EFFECTS);
}

/* The routines take too long to hold the start. */
static void prepare_task(void *arg)
{
    (void)arg;
    ready = prepare() == ESP_OK;
    if (!ready) board_part_started(AR_PART_HAPTICS, false);
    vTaskDelete(NULL);
}

/* Without a calibration the motor's frequency is unknown: goes through the
 * usual ones, so that one of them is felt if there is a motor. */
static esp_err_t sweep(void)
{
    ESP_RETURN_ON_ERROR(write_register(REG_LEVEL, LEVEL_FULL), TAG, "level");
    ESP_RETURN_ON_ERROR(write_register(REG_MODE, MODE_LEVEL), TAG, "mode");
    for (uint8_t period = PERIOD_FIRST; period <= PERIOD_LAST; period += 2) {
        ESP_RETURN_ON_ERROR(write_register(REG_PERIOD, period), TAG, "period");
        vTaskDelay(pdMS_TO_TICKS(PERIOD_MS));
    }
    return ESP_OK;
}

static void sweep_task(void *arg)
{
    uint8_t status = 0;
    (void)arg;
    esp_err_t err = sweep();
    read_register(REG_STATUS, &status);
    /* Whatever happened, the motor must not be left on. */
    if (write_register(REG_LEVEL, 0) != ESP_OK || write_register(REG_MODE, MODE_EFFECTS) != ESP_OK) err = ESP_FAIL;
    ESP_LOGI(TAG, "sweep: %s (status 0x%02x)", esp_err_to_name(err), status);
    sweeping = false;
    vTaskDelete(NULL);
}

ar_part_state_t haptics_start(i2c_master_bus_handle_t bus)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = ADDRESS,
        .scl_speed_hz = 400 * 1000,
    };
    uint8_t status = 0;

    if (bus == NULL) return AR_PART_ABSENT;
    if (i2c_master_probe(bus, ADDRESS, TIMEOUT_MS) != ESP_OK) {
        ESP_LOGW(TAG, "no vibration chip on the touch bus");
        return AR_PART_ABSENT;
    }
    if (i2c_master_bus_add_device(bus, &config, &chip) != ESP_OK || read_register(REG_STATUS, &status) != ESP_OK) return AR_PART_FAILED;
    ESP_LOGI(TAG, "chip id %d", STATUS_ID(status));
    if (STATUS_ID(status) != ID_DRV2605L) return AR_PART_ABSENT;
    if (xTaskCreatePinnedToCore(prepare_task, "haptics", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) != pdPASS) return AR_PART_FAILED;
    return AR_PART_READY;
}

void ar_hal_vibrate(ar_vibration_t vibration)
{
    if (!ready || sweeping) return;
    if (vibration == AR_VIBRATION_LONG && !calibrated) {
        sweeping = true;
        if (xTaskCreatePinnedToCore(sweep_task, "haptics", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) != pdPASS) sweeping = false;
        return;
    }
    if (write_register(REG_GO, 0) != ESP_OK ||
        write_register(REG_SEQUENCE, vibration == AR_VIBRATION_TICK ? EFFECT_TICK : EFFECT_LONG) != ESP_OK ||
        write_register(REG_GO, 1) != ESP_OK) ESP_LOGW(TAG, "no vibration");
}
