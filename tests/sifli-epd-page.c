/* SPDX-License-Identifier: MIT */
/* Host test of targets/sifli-sf32lb57-epd-gyd7n6/host/epd_page.c: a page of
 * Gray8Class pixels is moved one pixel at a time and converted again; the moved
 * planes hold the same. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "epd_page.h"
#include "epd_tone.h"

#define FAIL(...)                                                                                  \
  do {                                                                                             \
    printf(__VA_ARGS__);                                                                           \
    printf("\n");                                                                                  \
    exit(1);                                                                                       \
  } while (0)

enum { W = EPD_PAGE_WIDTH, H = EPD_PAGE_HEIGHT, SIDE = EPD_PAGE_SIDE };

static uint16_t drawn[H][W], source[H][W]; /* gray, then class */
static epd_page page;
static uint32_t rails[SIDE], area[SIDE], moved_rails[SIDE], moved_area[SIDE];

static unsigned pick(unsigned end) { return (unsigned)rand() % end; }

static unsigned convert(unsigned strip, unsigned column) {
  const unsigned x = column * SIDE, width = W - x < SIDE ? W - x : SIDE;
  return epd_tone_rails((const uint8_t *)&drawn[strip * SIDE][x], W * 2u, width, rails, area);
}

/* Area whose gray is `least` or more; from 247 on it is the panel's white. */
static bool all_white(unsigned strip, unsigned column, unsigned least) {
  for (unsigned y = strip * SIDE; y < (strip + 1u) * SIDE; ++y)
    for (unsigned x = column * SIDE; x < (column + 1u) * SIDE && x < W; ++x)
      if (drawn[y][x] >> 8 != EPD_TONE_AREA || (drawn[y][x] & 255u) < least)
        return false;
  return true;
}

static void draw(unsigned strip, unsigned column) {
  if (all_white(strip, column, 255))
    epd_page_put_white(strip, column);
  else {
    const unsigned flags = convert(strip, column);
    epd_page_put(strip, column, rails, area, flags);
  }
}

/* Text on white, a black shape, and with `tones` flat grays. */
static void paint(bool tones) {
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      drawn[y][x] = 0xffu | EPD_TONE_AREA << 8;
  for (unsigned i = 0; i < 24u; ++i) {
    const unsigned x = pick(W - 8u), y = pick(H - 8u);
    const unsigned right = x + 1u + pick(W - x), bottom = y + 1u + pick(90);
    const unsigned kind = pick(tones ? 4 : 2), gray = kind == 2u ? pick(256) : 0u;
    for (unsigned py = y; py < bottom && py < H; ++py)
      for (unsigned px = x; px < right && px < W; ++px)
        if (kind == 0u) {
          if (pick(3) == 0u)
            drawn[py][px] = (uint16_t)(pick(256) | (1u + pick(3)) << 8);
        } else
          drawn[py][px] = (uint16_t)(gray | EPD_TONE_AREA << 8);
  }
  for (unsigned strip = 0; strip < EPD_PAGE_STRIPS; ++strip)
    for (unsigned column = 0; column < EPD_PAGE_COLUMNS; ++column)
      draw(strip, column);
}

static void check(const uint32_t *changed) {
  for (unsigned strip = 0; strip < EPD_PAGE_STRIPS; ++strip)
    for (unsigned column = 0; column < EPD_PAGE_COLUMNS; ++column) {
      const unsigned x = column * SIDE, width = W - x < SIDE ? W - x : SIDE;
      const unsigned flags = convert(strip, column);
      const unsigned moved = epd_page_get(strip, column, moved_rails, moved_area);
      for (unsigned i = 0; i < width; ++i)
        if (rails[i] != moved_rails[i] || area[i] != moved_area[i])
          FAIL("strip %u column %u row %u: rails %08x area %08x, wanted %08x %08x", strip, column,
               i, moved_rails[i], moved_area[i], rails[i], area[i]);
      if ((flags & ~moved) != 0u)
        FAIL("strip %u column %u: flags %u, wanted %u", strip, column, moved, flags);
      if ((moved & EPD_PAGE_WHITE) != 0u && (moved != EPD_PAGE_WHITE || !all_white(strip, column, 247)))
        FAIL("strip %u column %u is not white", strip, column);
      if (changed != NULL && (changed[strip] >> column & 1u) == 0u)
        for (unsigned y = strip * SIDE; y < (strip + 1u) * SIDE; ++y)
          for (unsigned px = x; px < x + width; ++px) {
            const unsigned now = drawn[y][px], was = source[y][px];
            if ((now & 255u) != (was & 255u) && ((now & 255u) == 0u || (now & 255u) == 255u) &&
                ((was & 255u) == 0u || (was & 255u) == 255u))
              FAIL("strip %u column %u changed", strip, column);
          }
    }
}

static unsigned accepted, declined;

static void move(int dx, int dy) {
  const unsigned width = W - (unsigned)abs(dx), height = H - (unsigned)abs(dy);
  epd_page_rect to = {.x0 = pick(width), .y0 = pick(height)};
  if (pick(3) == 0u)
    to.x0 = 0;
  to.x1 = pick(3) == 0u ? width : to.x0 + 1u + pick(width - to.x0);
  to.y1 = pick(3) == 0u ? height : to.y0 + 1u + pick(height - to.y0);
  to.x0 += dx > 0 ? (unsigned)dx : 0u;
  to.x1 += dx > 0 ? (unsigned)dx : 0u;
  to.y0 += dy > 0 ? (unsigned)dy : 0u;
  to.y1 += dy > 0 ? (unsigned)dy : 0u;
  if (!epd_page_movable(&to, dx, dy)) {
    ++declined;
    return;
  }
  ++accepted;
  memcpy(source, drawn, sizeof(source));
  for (unsigned y = to.y0; y < to.y1; ++y)
    for (unsigned x = to.x0; x < to.x1; ++x)
      drawn[y][x] = source[(int)y - dy][(int)x - dx];
  uint32_t changed[EPD_PAGE_STRIPS] = {0};
  epd_page_move(&to, dx, dy, changed);
  check(changed);
}

int main(void) {
  epd_tone_init();
  epd_page_init(&page);
  srand(1);
  for (unsigned round = 0; round < 60u; ++round) {
    paint(round % 2u != 0u);
    check(NULL);
    for (unsigned i = 0; i < 12u; ++i) {
      const int far = i % 4u == 3u ? 300 : 40;
      const int step = i % 3u == 2u ? 8 : 1;
      const int dy = ((int)pick(2u * (unsigned)far + 1u) - far) * step;
      const int dx = i % 2u == 0u ? 0 : ((int)pick(2u * (unsigned)far + 1u) - far) * (far < 300 ? step : 1);
      move(dx, dy / (far < 300 ? 1 : step));
    }
  }
  if (accepted < 300u || declined < 20u)
    FAIL("%u moves, %u declined", accepted, declined);
  printf("done: %u moves, %u declined\n", accepted, declined);
  return 0;
}
