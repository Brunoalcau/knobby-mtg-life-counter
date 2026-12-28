#pragma once

#include <stdbool.h>

/* There is one radio. A room borrows it from the usual Wi-Fi, which comes back
 * afterwards if it was on. Both wait: never call them from the UI. */
bool wifi_lend_radio(void);
void wifi_return_radio(void);
