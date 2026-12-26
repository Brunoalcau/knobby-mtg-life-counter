#include "apps.h"
#include "board.h"
#include "metrics.h"

#include "ar_health.h"
#include "ar_shell.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Upper bound for one idle wait. A knob event ends the wait early. */
#define IDLE_MAX_MS 5

/* This task is the only one that calls LVGL. */
void app_main(void)
{
    board_start();
    ar_health_start();
    if (!ar_health_safe_mode()) apps_register();
    ar_shell_start();

    for (;;) {
        metrics_input_handled();
        uint32_t idle_ms = ar_shell_step();
        if (ar_shell_ready()) metrics_interactive();
        metrics_report_if_due();

        if (idle_ms < 1) idle_ms = 1;
        if (idle_ms > IDLE_MAX_MS) idle_ms = IDLE_MAX_MS;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(idle_ms));
    }
}
