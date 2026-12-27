/* SPDX-License-Identifier: MIT */
#include "epd_hold.h"

#include <string.h>

#ifdef EPD_HOLD_TEST
#define HOLD_CODE(name) name
#else
#include "mem_section.h"
#define HOLD_CODE(name) L1_RET_CODE_SECT(epd_hold, name)
#endif

void epd_hold_init(epd_hold_block *blocks, unsigned count) {
  for (unsigned i = 0; i < count; ++i) {
    memset(blocks[i].shown, 0xff, sizeof(blocks[i].shown));
    memset(blocks[i].home, 0xff, sizeof(blocks[i].home));
    memset(blocks[i].solid, 0, sizeof(blocks[i].solid));
    memset(blocks[i].held, 0, sizeof(blocks[i].held));
    memset(blocks[i].since, 0, sizeof(blocks[i].since));
  }
}

/* The pixels of `among` whose time began at least `ticks` ago. */
static inline uint32_t older(const uint8_t *since, uint32_t among, uint8_t now, uint8_t ticks) {
  uint32_t out = 0;
  for (; among != 0u; among &= among - 1u) {
    const unsigned i = (unsigned)__builtin_ctz(among);
    out |= (uint32_t)((uint8_t)(now - since[i]) >= ticks) << i;
  }
  return out;
}

static inline void stamp(uint8_t *since, uint32_t among, uint8_t now) {
  if (among == UINT32_MAX) {
    memset(since, now, EPD_HOLD_SIDE);
    return;
  }
  for (; among != 0u; among &= among - 1u)
    since[__builtin_ctz(among)] = now;
}

/* The pixels of `among`, shown as `shown`, whose visit began long enough ago. */
static inline uint32_t since_both(const uint8_t *since, uint32_t among, uint32_t shown, uint8_t now,
                                  uint8_t black, uint8_t white) {
  return older(since, among & ~shown, now, black) | older(since, among & shown, now, white);
}

static inline uint32_t finished(const uint8_t *since, uint32_t among, uint32_t shown, uint8_t now) {
  return since_both(since, among, shown, now, EPD_HOLD_BLACK_TICKS, EPD_HOLD_WHITE_TICKS);
}

/* The visit is as old as one that ends after the longest wait. */
enum {
  BLACK_CUT = EPD_HOLD_BLACK_TICKS - EPD_HOLD_BLACK_LATE,
  WHITE_CUT = EPD_HOLD_WHITE_TICKS - EPD_HOLD_WHITE_LATE,
};

bool HOLD_CODE(epd_hold_draw)(epd_hold_block *block, unsigned rows, uint32_t fast[EPD_HOLD_SIDE],
                              const uint32_t area[EPD_HOLD_SIDE], uint32_t tick) {
  const uint8_t now = (uint8_t)tick;
  uint32_t holding = 0;
  for (unsigned row = 0; row < rows; ++row) {
    const uint32_t shown = block->shown[row], change = fast[row] ^ shown;
    /* A held pixel that is wanted at its rail again: the shape is back. */
    uint32_t held = block->held[row] & change;
    if (change == 0u) {
      block->held[row] = 0;
      block->solid[row] |= area[row];
      continue;
    }
    uint8_t *const since = block->since + row * EPD_HOLD_SIDE;
    const uint32_t fresh = change & ~held;
    /* On its way home: the pixel was not at home, for less than HOME_TICKS. */
    const uint32_t visit = fresh & (shown ^ block->home[row]);
    const uint32_t moved = older(since, visit, now, EPD_HOLD_HOME_TICKS);
    block->home[row] ^= moved;
    uint32_t wait = visit & ~moved & block->solid[row];
    wait = older(since, wait, now, EPD_HOLD_VISIT_TICKS);
    wait &= ~finished(since, wait, shown, now);
    const uint32_t cut = wait & ~since_both(since, wait, shown, now, BLACK_CUT, WHITE_CUT);
    stamp(since, cut & ~shown, (uint8_t)(now - BLACK_CUT));
    stamp(since, cut & shown, (uint8_t)(now - WHITE_CUT));
    const uint32_t pass = fresh & ~wait;
    held |= wait;
    stamp(since, pass, now);
    block->shown[row] = shown ^ pass;
    block->solid[row] = (block->solid[row] & ~pass) | (area[row] & ~held);
    block->held[row] = held;
    holding |= held;
    fast[row] = shown ^ pass;
  }
  return holding != 0u;
}

bool HOLD_CODE(epd_hold_release)(epd_hold_block *block, unsigned rows,
                                 uint32_t change[EPD_HOLD_SIDE], uint32_t fast[EPD_HOLD_SIDE],
                                 uint32_t tick, bool *holding) {
  const uint8_t now = (uint8_t)tick;
  uint32_t any = 0, left = 0;
  for (unsigned row = 0; row < rows; ++row) {
    uint8_t *const since = block->since + row * EPD_HOLD_SIDE;
    const uint32_t held = block->held[row];
    const uint32_t over = held == 0u ? 0u : finished(since, held, block->shown[row], now);
    stamp(since, over, now);
    block->shown[row] ^= over;
    block->solid[row] &= ~over;
    block->held[row] = held & ~over;
    change[row] = over;
    fast[row] = block->shown[row];
    any |= over;
    left |= held & ~over;
  }
  *holding = left != 0u;
  return any != 0u;
}

void epd_hold_settle(epd_hold_block *block, unsigned rows, uint32_t tick) {
  for (unsigned row = 0; row < rows; ++row) {
    const uint32_t visit = (block->shown[row] ^ block->home[row]) & ~block->held[row];
    if (visit != 0u)
      block->home[row] ^= older(block->since + row * EPD_HOLD_SIDE, visit, (uint8_t)tick,
                                EPD_HOLD_HOME_TICKS);
  }
}
