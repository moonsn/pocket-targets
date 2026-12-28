/* SPDX-License-Identifier: MIT */
#include "epd_page.h"

#include <string.h>

#define GRAYS (EPD_PAGE_INK_GRAY | EPD_PAGE_AREA_GRAY | EPD_PAGE_DITHER)

static epd_page *page;
static uint8_t flags[EPD_PAGE_STRIPS][EPD_PAGE_COLUMNS];

static inline unsigned least(unsigned a, unsigned b) { return a < b ? a : b; }
static inline unsigned most(unsigned a, unsigned b) { return a > b ? a : b; }

/* The gate rows of a block: `first` holds its last pixel column. */
static inline unsigned gates(unsigned column, unsigned *first) {
  const unsigned x = column * EPD_PAGE_SIDE;
  const unsigned width = least(EPD_PAGE_WIDTH - x, EPD_PAGE_SIDE);
  *first = EPD_PAGE_WIDTH - x - width;
  return width;
}

void epd_page_init(epd_page *planes) {
  page = planes;
  memset(page, 0xff, sizeof(*page));
  memset(flags, EPD_PAGE_WHITE, sizeof(flags));
}

void epd_page_put(unsigned strip, unsigned column, const uint32_t rails[EPD_PAGE_SIDE],
                  const uint32_t area[EPD_PAGE_SIDE], unsigned about) {
  unsigned first;
  const size_t size = gates(column, &first) * sizeof(uint32_t);
  memcpy(&page->rails[strip][first], rails, size);
  memcpy(&page->area[strip][first], area, size);
  flags[strip][column] = (uint8_t)about;
}

void epd_page_put_white(unsigned strip, unsigned column) {
  if (flags[strip][column] == EPD_PAGE_WHITE)
    return;
  unsigned first;
  const size_t size = gates(column, &first) * sizeof(uint32_t);
  memset(&page->rails[strip][first], 0xff, size);
  memset(&page->area[strip][first], 0xff, size);
  flags[strip][column] = EPD_PAGE_WHITE;
}

unsigned epd_page_get(unsigned strip, unsigned column, uint32_t rails[EPD_PAGE_SIDE],
                      uint32_t area[EPD_PAGE_SIDE]) {
  unsigned first;
  const size_t size = gates(column, &first) * sizeof(uint32_t);
  memcpy(rails, &page->rails[strip][first], size);
  memcpy(area, &page->area[strip][first], size);
  return flags[strip][column];
}

/* The gray flags of the blocks a rectangle touches, and EPD_PAGE_WHITE when all
 * of them are white. */
static unsigned about(uint8_t (*of)[EPD_PAGE_COLUMNS], const epd_page_rect *r) {
  unsigned any = 0, all = EPD_PAGE_WHITE;
  for (unsigned strip = r->y0 / EPD_PAGE_SIDE; strip * EPD_PAGE_SIDE < r->y1; ++strip)
    for (unsigned column = r->x0 / EPD_PAGE_SIDE; column * EPD_PAGE_SIDE < r->x1; ++column) {
      any |= of[strip][column];
      all &= of[strip][column];
    }
  return (any & GRAYS) | all;
}

static epd_page_rect from(const epd_page_rect *to, int dx, int dy) {
  return (epd_page_rect){.x0 = (unsigned)((int)to->x0 - dx),
                         .y0 = (unsigned)((int)to->y0 - dy),
                         .x1 = (unsigned)((int)to->x1 - dx),
                         .y1 = (unsigned)((int)to->y1 - dy)};
}

bool epd_page_movable(const epd_page_rect *to, int dx, int dy) {
  /* The pattern repeats every 8 pixels. */
  if (((unsigned)dx & 7u) == 0u && ((unsigned)dy & 7u) == 0u)
    return true;
  const epd_page_rect source = from(to, dx, dy);
  return (about(flags, &source) & EPD_PAGE_DITHER) == 0u;
}

typedef struct {
  unsigned first, end;   /* gate rows that take new pixels */
  int step;              /* 1, or -1 to read a row before it is overwritten */
  int across;            /* from a row to the one its pixels come from */
  unsigned up;           /* bits */
  const uint32_t mask;   /* bits that take new pixels */
} shift;

/* Returns the bits that changed. */
static uint32_t move_plane(uint32_t *out, const uint32_t *near, const uint32_t *far,
                           const shift *by) {
  const unsigned up = by->up, down = 31u - up;
  const uint32_t mask = by->mask;
  const int across = by->across, step = by->step;
  uint32_t changed = 0;
  int row = step > 0 ? (int)by->first : (int)by->end - 1;
  for (unsigned left = by->end - by->first; left != 0u; --left, row += step) {
    const uint32_t old = out[row];
    const uint32_t moved = near[row + across] << up | far[row + across] >> 1 >> down;
    const uint32_t change = (old ^ moved) & mask;
    out[row] = old ^ change;
    changed |= change;
  }
  return changed;
}

static uint32_t all_of(const uint32_t *words, unsigned count) {
  uint32_t all = UINT32_MAX;
  for (unsigned i = 0; i < count; ++i)
    all &= words[i];
  return all;
}

void epd_page_move(const epd_page_rect *to, int dx, int dy, uint32_t changed[EPD_PAGE_STRIPS]) {
  if (to->x0 >= to->x1 || to->y0 >= to->y1)
    return;
  static uint8_t before[EPD_PAGE_STRIPS][EPD_PAGE_COLUMNS];
  memcpy(before, flags, sizeof(before));
  const unsigned top = to->y0 / EPD_PAGE_SIDE, bottom = (to->y1 - 1u) / EPD_PAGE_SIDE;
  const unsigned left = to->x0 / EPD_PAGE_SIDE, right = (to->x1 - 1u) / EPD_PAGE_SIDE;
  /* A strip takes its pixels from the strip `strips` above it and the next one. */
  const unsigned up = (unsigned)dy & 31u;
  const int strips = (dy - (int)up) / (int)EPD_PAGE_SIDE;
  for (unsigned i = 0; i <= bottom - top; ++i) {
    /* Sources are read before they are overwritten. */
    const unsigned strip = dy > 0 ? bottom - i : top + i;
    const unsigned y = strip * EPD_PAGE_SIDE;
    const unsigned y0 = most(to->y0, y), y1 = least(to->y1, y + EPD_PAGE_SIDE);
    const uint32_t mask = UINT32_MAX >> (EPD_PAGE_SIDE - (y1 - y0)) << (y0 - y);
    /* A strip outside the screen has no pixel that the mask keeps. */
    const int near = (int)strip - strips, far = near - 1;
    const unsigned near_strip = near >= 0 && near < (int)EPD_PAGE_STRIPS ? (unsigned)near : strip;
    const unsigned far_strip = far >= 0 && far < (int)EPD_PAGE_STRIPS ? (unsigned)far : strip;
    for (unsigned j = 0; j <= right - left; ++j) {
      /* Gate rows run against x. */
      const unsigned column = dx > 0 ? right - j : left + j;
      const unsigned x = column * EPD_PAGE_SIDE;
      const epd_page_rect part = {.x0 = most(to->x0, x),
                                  .y0 = y0,
                                  .x1 = least(to->x1, x + EPD_PAGE_SIDE),
                                  .y1 = y1};
      const epd_page_rect source = from(&part, dx, dy);
      const unsigned own = before[strip][column];
      unsigned now = about(before, &source);
      if ((now & own & EPD_PAGE_WHITE) != 0u)
        continue;
      unsigned first;
      const unsigned rows = gates(column, &first);
      const shift by = {.first = EPD_PAGE_WIDTH - part.x1,
                        .end = EPD_PAGE_WIDTH - part.x0,
                        .step = dx > 0 ? 1 : -1,
                        .across = dx,
                        .up = up,
                        .mask = mask};
      const uint32_t change =
          move_plane(page->rails[strip], page->rails[near_strip], page->rails[far_strip], &by) |
          move_plane(page->area[strip], page->area[near_strip], page->area[far_strip], &by);
      if (mask != UINT32_MAX || by.end - by.first != rows)
        now |= own;
      now &= GRAYS;
      if (all_of(&page->area[strip][first], rows) == UINT32_MAX) {
        now &= ~EPD_PAGE_INK_GRAY;
        if (now == 0u && all_of(&page->rails[strip][first], rows) == UINT32_MAX)
          now = EPD_PAGE_WHITE;
      }
      flags[strip][column] = (uint8_t)now;
      if (change != 0u || now != own)
        changed[strip] |= 1u << column;
    }
  }
}
