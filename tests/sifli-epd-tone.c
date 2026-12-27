/* Host test of targets/sifli-sf32lb57-epd-gyd7n6/host/epd_tone.c: every pixel
 * of random blocks against the rules, one pixel at a time. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "epd_tone.h"

#define FAIL(...)                                                                                  \
  do {                                                                                             \
    printf(__VA_ARGS__);                                                                           \
    printf("\n");                                                                                  \
    exit(1);                                                                                       \
  } while (0)

#define STRIDE 1368u

/* The 8x8 Bayer matrix, from its recursive definition. */
static unsigned bayer(unsigned x, unsigned y, unsigned side) {
  static const unsigned two[2][2] = {{0, 2}, {3, 1}};
  if (side == 1u)
    return 0;
  return 4u * bayer(x % (side / 2u), y % (side / 2u), side / 2u) +
         two[y / (side / 2u) % 2u][x / (side / 2u) % 2u];
}

static unsigned level_of(unsigned gray) { return (2u * gray + 17u) / 34u; }

static unsigned rail_of(unsigned gray, unsigned class, unsigned x, unsigned y) {
  const unsigned level = level_of(gray);
  switch (class) {
  case EPD_TONE_AREA:
    if (gray < 32u || gray >= 224u)
      return gray >= 224u;
    return gray >= 32u + (2u * bayer(x % 8u, y % 8u, 8u) + 1u) * 192u / 128u;
  case EPD_TONE_EDGE:
    return gray >= 128u;
  case EPD_TONE_DARK_INK:
    return level == 15u;
  default:
    return level != 0u;
  }
}

static uint8_t strip[STRIDE * EPD_TONE_SIDE];
static uint32_t fast[EPD_TONE_SIDE], area[EPD_TONE_SIDE];
static uint8_t gray[EPD_TONE_SIDE * EPD_TONE_SIDE + 4u];

/* The first and last gray that an area shows as a pattern. */
static unsigned least_split = 256, most_split;
static void find_split(void) {
  for (unsigned value = 0; value < 256u; ++value) {
    unsigned white = 0;
    for (unsigned at = 0; at < 64u; ++at)
      white += rail_of(value, EPD_TONE_AREA, at % 8u, at / 8u);
    if (white == 0u || white == 64u)
      continue;
    most_split = value;
    if (least_split == 256u)
      least_split = value;
  }
}

static void check(unsigned width) {
  memset(gray, 0xa5, sizeof(gray));
  const unsigned flags = epd_tone_rails(strip, STRIDE, width, fast, area);
  unsigned expected = 0;
  epd_tone_levels(strip, STRIDE, width, gray);
  for (unsigned y = 0; y < EPD_TONE_SIDE; ++y)
    for (unsigned x = 0; x < width; ++x) {
      const uint8_t *const at = strip + y * STRIDE + 2u * x;
      const unsigned row = width - 1u - x;
      const unsigned level = level_of(at[0]), rail = rail_of(at[0], at[1], x, y);
      if (level > 0u && level < 15u)
        expected |= at[1] == EPD_TONE_AREA ? EPD_TONE_AREA_GRAY : EPD_TONE_INK_GRAY;
      if (at[1] == EPD_TONE_AREA && at[0] >= least_split && at[0] <= most_split)
        expected |= EPD_TONE_DITHER;
      if (gray[row * EPD_TONE_SIDE + y] != level)
        FAIL("(%u,%u) gray %u class %u: level %u, wanted %u", x, y, at[0], at[1],
             gray[row * EPD_TONE_SIDE + y], level);
      if ((fast[row] >> y & 1u) != rail)
        FAIL("(%u,%u) gray %u class %u: rail %u, wanted %u", x, y, at[0], at[1],
             (unsigned)(fast[row] >> y & 1u), rail);
      if ((area[row] >> y & 1u) != (at[1] == EPD_TONE_AREA))
        FAIL("(%u,%u) class %u: area %u", x, y, at[1], (unsigned)(area[row] >> y & 1u));
    }
  if (flags != expected)
    FAIL("flags %u, wanted %u", flags, expected);
  for (size_t i = width * EPD_TONE_SIDE; i < sizeof(gray); ++i)
    if (gray[i] != 0xa5)
      FAIL("byte %zu after %u columns was written", i, width);
}

int main(void) {
  epd_tone_init();
  find_split();
  /* The levels are ends of the scale: a pixel at a rail's gray is on it. */
  for (unsigned class = 0; class < 4u; ++class)
    for (unsigned value = 0; value < 256u; ++value) {
      for (unsigned y = 0; y < EPD_TONE_SIDE; ++y)
        for (unsigned x = 0; x < EPD_TONE_SIDE; ++x) {
          strip[y * STRIDE + 2u * x] = (uint8_t)value;
          strip[y * STRIDE + 2u * x + 1u] = (uint8_t)class;
        }
      check(EPD_TONE_SIDE);
      for (unsigned row = 0; row < EPD_TONE_SIDE; ++row)
        if ((level_of(value) == 0u && fast[row] != 0u) ||
            (level_of(value) == 15u && fast[row] != UINT32_MAX))
          FAIL("class %u gray %u leaves its rail", class, value);
    }
  /* A tone that brightens turns each pixel once. */
  uint32_t before[EPD_TONE_SIDE] = {0};
  for (unsigned value = 0; value < 256u; ++value) {
    for (unsigned y = 0; y < EPD_TONE_SIDE; ++y)
      for (unsigned x = 0; x < EPD_TONE_SIDE; ++x) {
        strip[y * STRIDE + 2u * x] = (uint8_t)value;
        strip[y * STRIDE + 2u * x + 1u] = EPD_TONE_AREA;
      }
    check(EPD_TONE_SIDE);
    for (unsigned row = 0; row < EPD_TONE_SIDE; ++row) {
      if ((before[row] & ~fast[row]) != 0u)
        FAIL("a pixel turned black while the tone went to %u", value);
      before[row] = fast[row];
    }
  }
  srand(1);
  for (unsigned round = 0; round < 3000u; ++round) {
    const unsigned repeat = 1u + (unsigned)rand() % 6u;
    for (unsigned y = 0; y < EPD_TONE_SIDE; ++y)
      for (unsigned x = 0; x < EPD_TONE_SIDE; ++x) {
        uint8_t *const at = strip + y * STRIDE + 2u * x;
        if (y > 0u && (unsigned)rand() % repeat != 0u) {
          memcpy(at, at - STRIDE, 2);
          continue;
        }
        at[0] = (uint8_t)rand();
        at[1] = (uint8_t)((unsigned)rand() % 4u);
      }
    check(round % 2u == 0u ? EPD_TONE_SIDE : 12u);
  }
  printf("done\n");
  return 0;
}
