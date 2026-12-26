#include "port_f118.h"
#include "port_metrics.h"

#include "knob.h"
#include "intro.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Upper bound for one idle wait. An encoder detent ends the wait early. */
#define UI_IDLE_MAX_MS 5

/* This task is the only one that calls LVGL. */
void app_main(void)
{
    f118_hardware_init();
    knob_gui();

    for (;;) {
        uint32_t idle_ms;

        knob_process_pending();
        metrics_input_handled();
        idle_ms = lv_timer_handler();
        if (lv_screen_active() != screen_intro) metrics_interactive();
        metrics_report_if_due();

        if (idle_ms < 1) idle_ms = 1;
        if (idle_ms > UI_IDLE_MAX_MS) idle_ms = UI_IDLE_MAX_MS;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(idle_ms));
    }
}
