/* SPDX-License-Identifier: MIT */
#include "epd_tone.h"

#include <string.h>

#ifdef EPD_TONE_TEST
#define TONE_CODE(name) name
#else
#include "mem_section.h"
#define TONE_CODE(name) L1_RET_CODE_SECT(epd_tone, name)
#endif

/* A table entry: the gray in the low nibble, then the rail, or that the mask
 * decides the rail, and whether the pixel shows an area color. */
#define WHITE 0x10u
#define MASKED 0x20u
#define AREA 0x40u
#define TONES 256u

/* Grays the mask leaves at their rail. */
#define DARK_END 32u
#define LIGHT_END 224u

static uint8_t table[4u * TONES];
/* A tone at or above the threshold of its position, [x][y], is white. The
 * matrix repeats every 8 pixels of the screen, so blocks need no position. */
static uint8_t threshold[8][8];

/* round(gray / 17) */
static inline unsigned quantize(unsigned gray) { return (gray + 8u) * 241u >> 12; }

void epd_tone_init(void) {
  for (unsigned y = 0; y < 8u; ++y)
    for (unsigned x = 0; x < 8u; ++x) {
      /* Bayer: interleave the bits of x ^ y and y, lowest bit first. */
      unsigned order = 0;
      for (unsigned bit = 0; bit < 3u; ++bit)
        order = order << 2 | ((x ^ y) >> bit & 1u) << 1 | (y >> bit & 1u);
      threshold[x][y] =
          (uint8_t)(DARK_END + (2u * order + 1u) * (LIGHT_END - DARK_END) / 128u);
    }
  for (unsigned gray = 0; gray < TONES; ++gray) {
    const unsigned level = quantize(gray);
    /* A pixel whose gray is a rail is driven there and needs no convergence. */
    const unsigned rail = level == 15u ? WHITE : 0u;
    table[EPD_TONE_AREA * TONES + gray] =
        (uint8_t)(AREA | level | (gray < DARK_END ? 0u : gray >= LIGHT_END ? WHITE : MASKED));
    table[EPD_TONE_EDGE * TONES + gray] = (uint8_t)(level | (gray >= 128u ? WHITE : 0u));
    table[EPD_TONE_DARK_INK * TONES + gray] = (uint8_t)(level | rail);
    table[EPD_TONE_LIGHT_INK * TONES + gray] = (uint8_t)(level | (level > 0u ? WHITE : 0u));
  }
}

/* Two pixels of a row. A pixel is its gray, then its class: an index of the
 * table. */
static inline uint32_t pair(const uint8_t *at) {
  uint32_t value;
  memcpy(&value, at, sizeof(value));
  return value & ((4u * TONES - 1u) * 0x10001u);
}

/* One column of four rows, of which a pair holds each. */
static inline uint32_t column(const uint32_t rows[4], unsigned shift, const uint8_t *limits,
                              uint32_t *levels, uint32_t *areas) {
  uint32_t white = 0, four = 0, area = 0;
  for (unsigned i = 0; i < 4u; ++i) {
    const uint32_t value = rows[i] >> shift & 0xffffu;
    const uint32_t entry = table[value];
    const uint32_t rail = (entry & MASKED) != 0u ? (value & 0xffu) >= limits[i] : entry >> 4 & 1u;
    area |= (entry >> 6) << i;
    four |= (entry & 15u) << (8u * i);
    white |= rail << i;
  }
  *levels = four;
  *areas = area;
  return white;
}

void TONE_CODE(epd_tone_block)(const uint8_t *pixels, size_t stride, unsigned width,
                               uint32_t fast[EPD_TONE_SIDE],
                               uint8_t gray[EPD_TONE_SIDE * EPD_TONE_SIDE],
                               uint32_t area[EPD_TONE_SIDE]) {
  for (unsigned x = 0; x < width; x += 2u) {
    const uint8_t *at = pixels + 2u * x;
    const unsigned row = width - 1u - x;
    uint8_t *levels = gray + row * EPD_TONE_SIDE;
    uint32_t left = 0, right = 0, left_area = 0, right_area = 0;
    for (unsigned y = 0; y < EPD_TONE_SIDE; y += 4u, levels += 4) {
      const uint32_t rows[4] = {pair(at), pair(at + stride), pair(at + 2u * stride),
                                pair(at + 3u * stride)};
      uint32_t first, second, first_area, second_area;
      at += 4u * stride;
      const uint32_t entry = table[rows[0] & 0xffffu];
      if (rows[0] == rows[1] && rows[0] == rows[2] && rows[0] == rows[3] &&
          (rows[0] & 0xffffu) == rows[0] >> 16 && (entry & MASKED) == 0u) {
        /* Eight equal pixels off the mask: most of a page. */
        first = second = (entry & 15u) * 0x01010101u;
        first_area = second_area = (entry >> 6) * 15u;
        left |= (entry >> 4 & 1u) * 15u << y;
        right |= (entry >> 4 & 1u) * 15u << y;
      } else {
        left |= column(rows, 0, threshold[x & 7u] + (y & 4u), &first, &first_area) << y;
        right |= column(rows, 16, threshold[(x + 1u) & 7u] + (y & 4u), &second, &second_area)
                 << y;
      }
      left_area |= first_area << y;
      right_area |= second_area << y;
      memcpy(levels, &first, sizeof(first));
      memcpy(levels - EPD_TONE_SIDE, &second, sizeof(second));
    }
    fast[row] = left;
    fast[row - 1u] = right;
    area[row] = left_area;
    area[row - 1u] = right_area;
  }
}
