#include "ar_shell.h"
#include "shell_screens.h"

#include "ar_event.h"
#include "ar_health.h"
#include "ar_storage.h"

static bool ready;

void ar_shell_start(void)
{
    shell_brightness_restore();
    shell_rest_restore();
    shell_sound_restore();
    ar_nav_push(&shell_boot_screen, NULL);
    ar_nav_process();
}

static void handle_events(void)
{
    ar_event_t event;

    while (ar_event_take(&event)) {
        switch (event.type) {
        case AR_EVENT_KNOB:
            if (!shell_rest_wake()) ar_nav_knob((int)event.value);
            break;
        case AR_EVENT_COMMIT:
            ar_storage_commit();
            break;
        }
    }
}

uint32_t ar_shell_step(void)
{
    handle_events();
    ar_nav_process();
    if (!ready && ar_nav_current() == &shell_home_screen) {
        ready = true;
        /* From here on, swiping down opens the quick setting. */
        ar_nav_on_swipe_down(shell_brightness_open);
        /* Only now, so the radio never delays the Home. */
        if (!ar_health_safe_mode()) {
            shell_wifi_restore();
            shell_bluetooth_restore();
        }
        if (ar_health_trial_left_ms() > 0) ar_nav_push(&shell_finishing_screen, NULL);
    }
    uint32_t idle_ms = lv_timer_handler();
    if (ready) shell_rest_process();
    ar_storage_process();
    ar_health_process();
    return idle_ms;
}

bool ar_shell_ready(void)
{
    return ready;
}
