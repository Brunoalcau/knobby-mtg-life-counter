#pragma once

#include "ar_hal.h"

/* For people. */
const char *ar_part_name(ar_part_t part);

/* wanted has the bit 1 << part of each part. Returns the first one that is not
 * ready, or AR_PART_COUNT when all are. */
ar_part_t ar_parts_missing(uint32_t wanted);
