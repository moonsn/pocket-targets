/* SPDX-License-Identifier: MIT */
#include "epd_tone.h"

#include <stdbool.h>
#include <string.h>

#include "epd_bytes.h"

#ifdef EPD_TONE_TEST
#define TONE_CODE(name) name
#else
#include "mem_section.h"
#define TONE_CODE(name) L1_RET_CODE_SECT(epd_tone, name)
#endif

/* A tone at or above the threshold of its position is white. The matrix repeats
 * every 8 pixels of the screen, so blocks need no position. A word holds four
 * pixels of a row in the order of `gather`. The thresholds leave the grays below
 * 33 black and those from 222 on white. */
#define DARK_END 32u
#define LIGHT_END 224u
#define DITHER_FIRST 33u
#define DITHER_LAST 221u
static uint32_t threshold[8][2];

/* Grays from which the other classes are white: an edge from one half on, dark
 * ink only at the gray of white, light ink from the first gray after black. */
#define EDGE_LIMIT 0x80u
#define DARK_INK_LIMIT 0xf7u
#define LIGHT_INK_LIMIT 0x09u

/* round(gray / 17). A gray whose level is 0 or 15 is on a rail and needs no
 * convergence. */
static inline unsigned quantize(unsigned gray) { return (gray + 8u) * 241u >> 12; }
#define BETWEEN_FIRST 9u
#define BETWEEN_LAST 246u

/* Pixels 0, 2, 1, 3 of a row, from two words of two pixels: the grays, or the
 * classes when the words are shifted. */
#define EVEN_BYTES 0x00ff00ffu

void epd_tone_init(void) {
  static const uint8_t shift[4] = {0, 16, 8, 24};
  memset(threshold, 0, sizeof(threshold));
  for (unsigned y = 0; y < 8u; ++y)
    for (unsigned x = 0; x < 8u; ++x) {
      /* Bayer: interleave the bits of x ^ y and y, lowest bit first. */
      unsigned order = 0;
      for (unsigned bit = 0; bit < 3u; ++bit)
        order = order << 2 | ((x ^ y) >> bit & 1u) << 1 | (y >> bit & 1u);
      threshold[y][x / 4u] |=
          (DARK_END + (2u * order + 1u) * (LIGHT_END - DARK_END) / 128u) << shift[x % 4u];
    }
}

/* Exchange the bits of `mask` << `step` in a with those of `mask` in b. */
#define EXCHANGE(a, b, step, mask)                                                                 \
  do {                                                                                             \
    const uint32_t other = ((a) >> (step) ^ (b)) & (mask);                                         \
    (a) ^= other << (step);                                                                        \
    (b) ^= other;                                                                                  \
  } while (0)

/* Bit i of word j becomes bit j of word i. */
static inline void transpose(const uint32_t in[EPD_TONE_SIDE], uint32_t out[EPD_TONE_SIDE]) {
  for (unsigned i = 0; i < 8u; ++i) {
    uint32_t a = in[i], b = in[i + 8u], c = in[i + 16u], d = in[i + 24u];
    EXCHANGE(a, c, 16, 0x0000ffffu);
    EXCHANGE(b, d, 16, 0x0000ffffu);
    EXCHANGE(a, b, 8, 0x00ff00ffu);
    EXCHANGE(c, d, 8, 0x00ff00ffu);
    out[i] = a;
    out[i + 8u] = b;
    out[i + 16u] = c;
    out[i + 24u] = d;
  }
  for (uint32_t *at = out; at != out + EPD_TONE_SIDE; at += 8) {
    uint32_t a = at[0], b = at[1], c = at[2], d = at[3];
    uint32_t e = at[4], f = at[5], g = at[6], h = at[7];
    EXCHANGE(a, e, 4, 0x0f0f0f0fu);
    EXCHANGE(b, f, 4, 0x0f0f0f0fu);
    EXCHANGE(c, g, 4, 0x0f0f0f0fu);
    EXCHANGE(d, h, 4, 0x0f0f0f0fu);
    EXCHANGE(a, c, 2, 0x33333333u);
    EXCHANGE(b, d, 2, 0x33333333u);
    EXCHANGE(e, g, 2, 0x33333333u);
    EXCHANGE(f, h, 2, 0x33333333u);
    EXCHANGE(a, b, 1, 0x55555555u);
    EXCHANGE(c, d, 1, 0x55555555u);
    EXCHANGE(e, f, 1, 0x55555555u);
    EXCHANGE(g, h, 1, 0x55555555u);
    at[0] = a;
    at[1] = b;
    at[2] = c;
    at[3] = d;
    at[4] = e;
    at[5] = f;
    at[6] = g;
    at[7] = h;
  }
}

/* Does an area have a gray that the matrix splits? */
static bool __attribute__((noinline)) dithered(const uint8_t *pixels, size_t stride,
                                               unsigned width) {
  for (unsigned y = 0; y < EPD_TONE_SIDE; ++y, pixels += stride)
    for (unsigned x = 0; x < width; ++x)
      if (pixels[2u * x + 1u] == EPD_TONE_AREA && pixels[2u * x] >= DITHER_FIRST &&
          pixels[2u * x] <= DITHER_LAST)
        return true;
  return false;
}

unsigned TONE_CODE(epd_tone_rails)(const uint8_t *pixels, size_t stride, unsigned width,
                                   uint32_t fast[EPD_TONE_SIDE], uint32_t area[EPD_TONE_SIDE]) {
  const uint8_t *const block = pixels;
  /* Two white pixels of an area: most of a page. */
  const uint32_t paper = EVEN_BYTES | (uint32_t)EPD_TONE_AREA * 0x01000100u;
  /* The bits of pixels 0, 2, 1, 3. */
  const uint32_t bits = 0x01040208u;
  uint32_t rails[EPD_TONE_SIDE], areas[EPD_TONE_SIDE], turned[EPD_TONE_SIDE];
  uint32_t ink_gray = 0, area_gray = 0;
  for (unsigned y = 0; y < EPD_TONE_SIDE; ++y, pixels += stride) {
    const uint32_t *at = (const uint32_t *)(const void *)pixels;
    const uint32_t *const end = at + width / 2u;
    uint32_t matrix = threshold[y & 7u][0], next = threshold[y & 7u][1];
    uint32_t rail = 0, shows = 0;
    for (; at != end; at += 2) {
      const uint32_t first = at[0], second = at[1];
      const uint32_t limits = matrix;
      matrix = next;
      next = limits;
      if (first == paper && second == paper) {
        rail = rail << 4 | 15u;
        shows = shows << 4 | 15u;
        continue;
      }
      const uint32_t grays = (first & EVEN_BYTES) | (second & EVEN_BYTES) << 8;
      const uint32_t classes = (first >> 8 & EVEN_BYTES) | (second & ~EVEN_BYTES);
      const uint32_t odd = classes & 0x01010101u, ink = classes >> 1 & 0x01010101u;
      const uint32_t fixed = odd * EDGE_LIMIT ^ ink * DARK_INK_LIMIT ^
                             (odd & ink) * (EDGE_LIMIT ^ DARK_INK_LIMIT ^ LIGHT_INK_LIMIT);
      /* EPD_TONE_AREA is zero. */
      const uint32_t in_area = epd_pick4(0u, classes, UINT32_MAX, 0u);
      const uint32_t least = fixed ^ ((fixed ^ limits) & in_area);
      const uint32_t between = epd_within4(grays, BETWEEN_FIRST, BETWEEN_LAST);
      rail = rail << 4 | epd_sum4(epd_pick4(grays, least, bits, 0u));
      shows = shows << 4 | epd_sum4(in_area & bits);
      area_gray |= between & in_area;
      ink_gray |= between & ~in_area;
    }
    /* Column x + i is bit width - 1 - i, the number of its row. */
    rails[y] = rail;
    areas[y] = shows;
  }
  transpose(rails, turned);
  memcpy(fast, turned, width * sizeof(fast[0]));
  transpose(areas, turned);
  memcpy(area, turned, width * sizeof(area[0]));
  unsigned flags = ink_gray != 0u ? EPD_TONE_INK_GRAY : 0u;
  if (area_gray != 0u)
    flags |= EPD_TONE_AREA_GRAY | (dithered(block, stride, width) ? EPD_TONE_DITHER : 0u);
  return flags;
}

void TONE_CODE(epd_tone_levels)(const uint8_t *pixels, size_t stride, unsigned width,
                                uint8_t gray[EPD_TONE_SIDE * EPD_TONE_SIDE]) {
  for (unsigned y = 0; y < EPD_TONE_SIDE; ++y, pixels += stride) {
    uint8_t *out = gray + (width - 1u) * EPD_TONE_SIDE + y;
    for (unsigned x = 0; x < width; ++x, out -= EPD_TONE_SIDE)
      *out = (uint8_t)quantize(pixels[2u * x]);
  }
}
