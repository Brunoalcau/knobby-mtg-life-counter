#include "port_metrics.h"

#include "knob.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define REPORT_PERIOD_US (5LL * 1000 * 1000)
#define SAMPLE_COUNT 256
/* A detent that changes nothing on screen never gets its own frame. Do not
 * charge it to an unrelated frame drawn much later. */
#define LATENCY_MAX_US (500LL * 1000)

static const char *TAG = "metrics";

typedef struct {
    uint32_t values[SAMPLE_COUNT];
    uint32_t count;   /* samples in this period; may exceed SAMPLE_COUNT */
} samples_t;

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static samples_t frame_us;
static samples_t latency_us;
static int64_t frame_started_at;
static int64_t detent_at;         /* oldest detent not handled yet */
static int64_t handled_detent_at; /* handled, waiting for its frame to start */
static int64_t drawing_detent_at; /* the frame being drawn shows this one */
static int64_t first_frame_at;
static int64_t interactive_at;
static int64_t last_report_at;

static void add_sample(samples_t *samples, int64_t value)
{
    samples->values[samples->count % SAMPLE_COUNT] = (uint32_t)value;
    samples->count++;
}

void metrics_detent(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    if (detent_at == 0) detent_at = now;
    portEXIT_CRITICAL(&lock);
}

void metrics_input_handled(void)
{
    portENTER_CRITICAL(&lock);
    if (detent_at != 0) {
        if (handled_detent_at == 0) handled_detent_at = detent_at;
        detent_at = 0;
    }
    portEXIT_CRITICAL(&lock);
}

void metrics_frame_start(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    frame_started_at = now;
    drawing_detent_at = handled_detent_at;
    handled_detent_at = 0;
    portEXIT_CRITICAL(&lock);
}

void metrics_frame_done(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_SAFE(&lock);
    if (frame_started_at != 0) {
        add_sample(&frame_us, now - frame_started_at);
        frame_started_at = 0;
        if (first_frame_at == 0) first_frame_at = now;
    }
    if (drawing_detent_at != 0) {
        int64_t latency = now - drawing_detent_at;
        if (latency <= LATENCY_MAX_US) add_sample(&latency_us, latency);
        drawing_detent_at = 0;
    }
    portEXIT_CRITICAL_SAFE(&lock);
}

void metrics_interactive(void)
{
    if (interactive_at != 0) return;
    interactive_at = esp_timer_get_time();
    ESP_LOGI(TAG, "boot: first frame %lld ms, interactive %lld ms",
             first_frame_at / 1000, interactive_at / 1000);
}

static int compare_u32(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left;
    uint32_t b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

static void report_samples(const char *name, samples_t *samples)
{
    uint32_t kept = samples->count < SAMPLE_COUNT ? samples->count : SAMPLE_COUNT;
    if (kept == 0) return;
    qsort(samples->values, kept, sizeof(samples->values[0]), compare_u32);
    ESP_LOGI(TAG, "%s: n=%u median=%.1f p95=%.1f max=%.1f ms", name,
             (unsigned)samples->count,
             samples->values[kept / 2] / 1000.0,
             samples->values[(kept * 95) / 100] / 1000.0,
             samples->values[kept - 1] / 1000.0);
}

void metrics_report_if_due(void)
{
    static samples_t frames;
    static samples_t latencies;
    int64_t now = esp_timer_get_time();

    if (now - last_report_at < REPORT_PERIOD_US) return;
    last_report_at = now;

    portENTER_CRITICAL(&lock);
    memcpy(&frames, &frame_us, sizeof(frames));
    memcpy(&latencies, &latency_us, sizeof(latencies));
    frame_us.count = 0;
    latency_us.count = 0;
    portEXIT_CRITICAL(&lock);

    report_samples("frame", &frames);
    report_samples("encoder to panel", &latencies);
    ESP_LOGI(TAG, "dropped detents=%u, internal free=%u min=%u largest=%u, psram free=%u, ui stack left=%u",
             (unsigned)knob_dropped_events(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
