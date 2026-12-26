#include "board_internal.h"
#include "metrics.h"
#include "pins.h"

#include "ar_event.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

/* A detent is a low pulse on the pin of its direction. It counts when the pin
 * rises, if it stayed low long enough not to be contact noise. */
#define SAMPLE_US 1000
#define LOW_SAMPLES_MIN 3

typedef struct {
    gpio_num_t pin;
    int32_t direction;
    uint32_t low_samples;
} contact_t;

static const char *TAG = "knob";

static contact_t contacts[] = {
    {.pin = PIN_KNOB_CLOCKWISE, .direction = 1},
    {.pin = PIN_KNOB_COUNTERCLOCKWISE, .direction = -1},
};

static void sample(void *unused)
{
    (void)unused;
    for (int i = 0; i < 2; i++) {
        contact_t *contact = &contacts[i];
        if (gpio_get_level(contact->pin) == 0) {
            contact->low_samples++;
            continue;
        }
        if (contact->low_samples >= LOW_SAMPLES_MIN) {
            metrics_detent();
            ar_event_post(AR_EVENT_KNOB, contact->direction);
        }
        contact->low_samples = 0;
    }
}

static esp_err_t start(void)
{
    const gpio_config_t pins = {
        .pin_bit_mask = (1ULL << PIN_KNOB_CLOCKWISE) | (1ULL << PIN_KNOB_COUNTERCLOCKWISE),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    const esp_timer_create_args_t timer_config = {
        .callback = sample,
        .name = "knob",
        .skip_unhandled_events = true,
    };
    esp_timer_handle_t timer;

    ESP_RETURN_ON_ERROR(gpio_config(&pins), TAG, "pins");
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer_config, &timer), TAG, "timer");
    return esp_timer_start_periodic(timer, SAMPLE_US);
}

bool knob_start(void)
{
    esp_err_t err = start();
    if (err != ESP_OK) ESP_LOGE(TAG, "knob unavailable: %s", esp_err_to_name(err));
    return err == ESP_OK;
}
