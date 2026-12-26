#pragma once

#include <stdbool.h>

/* True if candidate is a later version than current. Both must be exactly
 * three numbers, as in "1.2.3"; anything else is never newer. */
bool ar_version_newer(const char *candidate, const char *current);
