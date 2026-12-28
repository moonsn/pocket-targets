/* SPDX-License-Identifier: MIT */
/* Gray8Class pixels to what the panel takes: the rail each pixel is driven to
 * at once, the 16-level gray it converges to when the screen is still, and
 * whether it shows an area color rather than text or an edge. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* PocketJS's POCKET_PIXEL_CLASS_*. */
enum { EPD_TONE_AREA, EPD_TONE_EDGE, EPD_TONE_DARK_INK, EPD_TONE_LIGHT_INK };

#define EPD_TONE_SIDE 32u

void epd_tone_init(void);

/* Both convert `width` columns, a multiple of four, and 32 rows of the portrait
 * screen, whose first pixel is (x, y) with both multiples of 32. `pixels` and
 * `stride` are aligned to four bytes. A pixel is its gray, then its class.
 * Output rows are the panel's gate rows, which run against x: row `width - 1 - i`
 * holds column x + i, and bit or byte j of it holds row y + j. */

/* A gray lies between the rails, so that the block has to converge once it is
 * still: in text or an edge, or in an area. */
#define EPD_TONE_INK_GRAY 1u
#define EPD_TONE_AREA_GRAY 2u
/* An area shows its gray as a pattern, which is fixed to the screen. */
#define EPD_TONE_DITHER 4u

/* The rails, and the pixels that show an area color. Returns the flags above. */
unsigned epd_tone_rails(const uint8_t *pixels, size_t stride, unsigned width,
                    uint32_t fast[EPD_TONE_SIDE], uint32_t area[EPD_TONE_SIDE]);
/* The 16-level grays, which a block that moves does not need. */
void epd_tone_levels(const uint8_t *pixels, size_t stride, unsigned width,
                     uint8_t gray[EPD_TONE_SIDE * EPD_TONE_SIDE]);
