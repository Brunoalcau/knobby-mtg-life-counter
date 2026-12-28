#include "board_internal.h"
#include "pins.h"

#include "ar_hal_devices.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* 15k over 10k, from the vendor's board file. */
#define DIVIDER_NUMERATOR 25
#define DIVIDER_DENOMINATOR 10
#define SAMPLES 8
#define TASK_STACK 4096
#define TASK_PRIORITY 1

/* Read on the board: 4.45 V on battery and 5.45 V on the cable. The second is
 * the converter's own limit (5.44 to 5.48 V, calculated), not a voltage. */
#define CABLE_MILLIVOLTS 4800

static const char *TAG = "supply";

static adc_oneshot_unit_handle_t converter;
static adc_cali_handle_t calibration;
static adc_channel_t channel;
static volatile bool ready;

static esp_err_t start(void)
{
    adc_oneshot_unit_init_cfg_t unit = {0};
    const adc_oneshot_chan_cfg_t input = {.atten = ADC_ATTEN_DB_0, .bitwidth = ADC_BITWIDTH_DEFAULT};

    ESP_RETURN_ON_ERROR(adc_oneshot_io_to_channel(PIN_SUPPLY_SENSE, &unit.unit_id, &channel), TAG, "pin");
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit, &converter), TAG, "unit");
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(converter, channel, &input), TAG, "channel");
    const adc_cali_line_fitting_config_t scheme = {
        .unit_id = unit.unit_id,
        .atten = ADC_ATTEN_DB_0,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    return adc_cali_create_scheme_line_fitting(&scheme, &calibration);
}

/* The driver calibrates the converter when it is opened. Measured on the board:
 * 1.55 s, too long to hold the start. */
static void start_task(void *arg)
{
    esp_err_t err = start();
    (void)arg;

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "voltage unavailable: %s", esp_err_to_name(err));
        board_part_started(AR_PART_BATTERY, false);
    }
    ready = err == ESP_OK;
    vTaskDelete(NULL);
}

bool supply_start(void)
{
    return xTaskCreatePinnedToCore(start_task, "supply", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1) == pdPASS;
}

int ar_hal_supply_millivolts(void)
{
    int sum = 0;

    if (!ready) return 0;
    for (int i = 0; i < SAMPLES; i++) {
        int millivolts;
        if (adc_oneshot_get_calibrated_result(converter, calibration, channel, &millivolts) != ESP_OK) return 0;
        sum += millivolts;
    }
    return sum / SAMPLES * DIVIDER_NUMERATOR / DIVIDER_DENOMINATOR;
}

bool ar_hal_supply_cable(void)
{
    return ar_hal_supply_millivolts() >= CABLE_MILLIVOLTS;
}
