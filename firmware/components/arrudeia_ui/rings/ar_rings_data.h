#pragma once

#include <stdint.h>

/* The rings of light, unrolled: AR_RINGS_RADII rows (half a pixel of
 * radius each) of AR_RINGS_ANGLES values from 0 to 31. Drawn and packed by
 * rings/generate.py, which explains the format. */
#define AR_RINGS_RADII 360
#define AR_RINGS_ANGLES 1024

extern const uint32_t ar_rings_packed_size;
extern const uint8_t ar_rings_packed[];
