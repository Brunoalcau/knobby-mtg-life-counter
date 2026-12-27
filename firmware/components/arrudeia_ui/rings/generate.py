#!/usr/bin/env python3
"""Draws the rings of the opening and writes them as ar_rings_data.c.

Needs numpy. Run it after changing the drawing:
    python3 generate.py

The drawing is ours and is stored unrolled: one row per half pixel of radius,
one column per step of angle, clockwise from the right. The device only has to
turn each group of rows. Values are light, from 0 to 31.
"""
import os
import numpy as np

RADII = 360          # half pixels
ANGLES = 1024
LEVELS = 31

radius = ((np.arange(RADII) + 0.5) / 2)[:, None]
angle = ((np.arange(ANGLES) + 0.5) * 360 / ANGLES)[None, :]


def ramp(distance):
    """1 inside, 0 outside, soft over one pixel."""
    return np.clip(distance + 0.5, 0, 1)


def arc(r_in, r_out, start=0.0, length=360.0, light=1.0):
    across = np.minimum(ramp(radius - r_in), ramp(r_out - radius))
    if length >= 360:
        return across * light * np.ones_like(angle)
    middle = start + length / 2
    away = np.abs((angle - middle + 180) % 360 - 180)
    along = ramp((length / 2 - away) * np.pi / 180 * radius)
    return across * along * light


def ray(at, r_in, r_out, width=1.4, light=1.0):
    """A line that points to the centre, with the same width all along."""
    away = np.abs((angle - at + 180) % 360 - 180) * np.pi / 180 * radius
    across = np.minimum(ramp(radius - r_in), ramp(r_out - radius))
    return across * ramp(width / 2 - away) * light


def dot(at, r, size, light=1.0):
    x = radius * np.cos(np.radians(angle - at)) - r
    y = radius * np.sin(np.radians(angle - at))
    return ramp(size - np.hypot(x, y)) * light


def triangle(at, r_base, r_tip, light=1.0):
    half = (radius - r_tip) / (r_base - r_tip) * abs(r_base - r_tip) * 0.75
    away = np.abs((angle - at + 180) % 360 - 180) * np.pi / 180 * radius
    low, high = sorted((r_base, r_tip))
    return np.minimum(ramp(radius - low), ramp(high - radius)) * ramp(half - away) * light


def blur(image, sigma):
    """Gaussian light around the lines, sigma in pixels."""
    size = np.arange(-int(sigma * 6), int(sigma * 6) + 1)
    kernel = np.exp(-(size / 2 / sigma) ** 2 / 2)
    kernel /= kernel.sum()
    padded = np.pad(image, ((len(size) // 2,) * 2, (0, 0)))
    image = np.stack([np.convolve(padded[:, c], kernel, "valid") for c in range(ANGLES)], axis=1)
    waves = np.fft.rfft(image, axis=1)
    order = np.arange(waves.shape[1])[None, :]
    return np.fft.irfft(waves * np.exp(-(order * sigma / radius) ** 2 / 2), ANGLES, axis=1)


def together(*parts):
    return np.maximum.reduce(parts)


rng = np.random.default_rng(4)

# Around the name: a level meter on one side, blocks on the other.
bars = [ray(150 + i * 2.6, 95, 98 + 13 * rng.random() ** 1.4 * (0.45 + 0.55 * np.sin(np.pi * (i + 1) / 82)) + 1, 1.5, 0.9) for i in range(81)]
meter = together(arc(91, 93, light=0.95), arc(97, 108, 12, 74, 0.5), arc(107, 109, 12, 74, 1), ray(12, 93, 109), ray(86, 93, 109),
                 *[arc(97, 104, 94 + i * 9, 6, 0.8) for i in range(5)], *bars)

# Beads on a thread.
beads = together(arc(113.4, 114.6, light=0.6), *[dot(20 + i * 4.5, 118, 1.25, 0.95) for i in range(24)],
                 *[dot(200 + i * 4.5, 118, 1.25, 0.95) for i in range(24)])

# The heavy ring.
blocks = [arc(127, 137, start + i * 8, 6.4, 0.72) for start, count in ((-60, 7), (100, 5), (190, 6)) for i in range(count)]
heavy = together(arc(122.5, 124.5, light=0.9), arc(125, 139, light=0.24), arc(139, 142, light=1), *blocks,
                 *[dot(8 + i * 12, 132, 1.1, 0.9) for i in range(7)], *[dot(248 + i * 9, 132, 1.1, 0.9) for i in range(5)],
                 triangle(94, 138, 126), triangle(184, 138, 126), triangle(-66, 138, 126))

# A ruler.
ruler = together(arc(145.4, 146.4, 30, 290, 0.75), *[ray(30 + i * 5, 146, 151 if i % 6 == 0 else 148.5, 1.1, 0.75) for i in range(59)])

# Four bright arcs, one for each side of the table.
sides = together(*[arc(152.5, 158.5, 45 + side * 90 - 24, 48, 0.95) for side in range(4)])

# And the seats around it: the edge steps in at every side.
seats = []
for side in range(4):
    at = 45 + side * 90
    seats += [arc(163, 164.8, at - 26, 52), arc(173.5, 175.3, at + 26, 38), ray(at - 26, 163, 175.3, 1.8), ray(at + 26, 163, 175.3, 1.8),
              ray(at + 45, 165, 170, 1.4, 0.8), ray(at + 37, 167, 170, 1.4, 0.5), ray(at + 53, 167, 170, 1.4, 0.5),
              arc(168, 171, at - 10, 20, 0.45)]
seats = together(*seats)

# (rows, drawing): the light of a group stays in its own rows, which turn together.
groups = [((88, 111), meter), ((111, 121), beads), ((121, 143.5), heavy), ((143.5, 151.5), ruler), ((151.5, 160.5), sides), ((160.5, 180), seats)]

picture = np.zeros((RADII, ANGLES))
for (first, last), drawing in groups:
    light = np.clip(drawing * 0.92 + 0.5 * blur(drawing, 1.8) + 0.7 * blur(drawing, 5), 0, 1)
    rows = (radius[:, 0] >= first) & (radius[:, 0] < last)
    picture[rows] = light[rows]
# The outermost light fades instead of being cut by the first row.
picture[:176] *= 0
values = np.rint(picture * LEVELS).astype(int)

# One byte: value << 3 | run of 1 to 7; run 0 means that the next byte is run - 8.
packed = bytearray()
flat = values.ravel()
ends = np.flatnonzero(np.diff(flat)) + 1
for start, end in zip(np.r_[0, ends], np.r_[ends, len(flat)]):
    left = int(end - start)
    while left > 0:
        run = min(left, 263)
        if run < 8:
            packed.append(int(flat[start]) << 3 | run)
        else:
            packed += bytes((int(flat[start]) << 3, run - 8))
        left -= run

here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "ar_rings_data.c"), "w") as out:
    out.write('/* Made by rings/generate.py: do not edit. */\n\n#include "ar_rings_data.h"\n\n')
    out.write("const uint32_t ar_rings_packed_size = %d;\n" % len(packed))
    out.write("const uint8_t ar_rings_packed[] = {\n")
    for i in range(0, len(packed), 24):
        out.write("    " + ",".join(str(b) for b in packed[i:i + 24]) + ",\n")
    out.write("};\n")
print(len(packed), "bytes")
