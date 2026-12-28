/* SPDX-License-Identifier: MIT */
/* The e-paper streaming core on a simulated controller and panel.
 *
 * One time slot is one gate row. The controller fetches a row per slot from
 * the bytes that reached memory, not from the CPU's view, and maps them
 * through the table the frame interrupt left. Every call the core makes to its
 * port can be preempted for a few rows or for more than a frame; that is when
 * rows are fetched, frames end, and written bytes land late.
 *
 * The model keeps the plan of every pixel and checks each fetched code against
 * it: no drive without a plan, the planned code in every planned frame, and
 * the planned number of frames when nothing interrupts it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "epd_stream.h"
#include "epd_stream_port.h"

enum { COLUMNS = 3, BLOCK_ROWS = 3, W = COLUMNS * 32, H = 12 + 2 * 32 };
enum { SLOTS = EPD_HEIGHT + 5 };

static struct {
  double fail, short_preempt, long_preempt, evict, delay_ops;
  unsigned budget, retire_wait;
  uint32_t starve_from, starve_to;
  double density;
  bool gray, delays, aborts;
} cfg;

typedef struct {
  bool active, tainted, white, driven;
  uint32_t first, end;
  unsigned got, want;
} plan;

typedef struct {
  bool active;
  uint8_t level, code;
  uint32_t next; /* the next frame of the batch it must receive */
} gray_plan;

static uint8_t state[EPD_PIXELS] __attribute__((aligned(64)));
static uint32_t target[EPD_HEIGHT * EPD_BLOCK_COLUMNS];
static uint8_t landed[H][W];
static plan plans[H][W];
static gray_plan grays[H][W];
static double ink[H][W];
static uint32_t table[256];
static bool scanning, stalled, in_interrupt, locked, retire_due, retiring, in_op;
static unsigned slot, retire_in;
static long start_in = -1;
static uint32_t frame_number, issued_first;
static bool issued_forced;
static uint32_t batch_first;
static uint8_t drive[64][EPD_CONVERGE_CODES];
static uint32_t drive_frames;
static bool batch_known;
static epd_stream_wave wave;

static struct {
  unsigned long done, stalls, repeats, tainted, early, late, grays_done, gray_cut, aborts;
} seen;

static uint8_t want_gray[H][W], want_fast[H][W];

/* ---- Random numbers and failure ------------------------------------------- */

static uint64_t seed_state;
static uint32_t rnd(void) {
  seed_state ^= seed_state << 13;
  seed_state ^= seed_state >> 7;
  seed_state ^= seed_state << 17;
  return (uint32_t)(seed_state >> 16);
}
static unsigned below(unsigned n) { return n == 0u ? 0u : rnd() % n; }
static bool chance(double p) { return (double)(rnd() & 0xffffffu) / (double)0x1000000 < p; }

#define FAIL(...)                                                                                  \
  do {                                                                                             \
    fprintf(stderr, "frame %u ring %u slot %u: ", frame_number, epd_stream_time(), slot);          \
    fprintf(stderr, __VA_ARGS__);                                                                  \
    fprintf(stderr, "\n");                                                                         \
    exit(1);                                                                                       \
  } while (0)

/* ---- Panel ---------------------------------------------------------------- */

static uint32_t expected(const plan *p, uint32_t time) {
  const uint32_t left = p->end - time;
  if (!p->white)
    return left >= 1u && left <= wave.black ? EPD_CODE_BLACK : EPD_CODE_HOLD;
  if (left >= 1u && left <= wave.white)
    return EPD_CODE_WHITE;
  return left > wave.white && left <= (uint32_t)wave.white + wave.pre ? EPD_CODE_BLACK
                                                                      : EPD_CODE_HOLD;
}

static void fetch(unsigned y) {
  const uint32_t time = epd_stream_time();
  for (unsigned x = 0; x < W; ++x) {
    const uint32_t code = stalled ? EPD_CODE_HOLD : table[landed[y][x]] & 3u;
    plan *const p = &plans[y][x];
    gray_plan *const g = &grays[y][x];
    if (!stalled) {
      if (g->active) {
        const bool running = batch_known && time - batch_first < drive_frames;
        const uint32_t frame = time - batch_first;
        const uint32_t want = running ? drive[frame][g->code] : EPD_CODE_HOLD;
        if (code != want)
          FAIL("(%u,%u) convergence code %u: drove %u, wanted %u", x, y, g->code, code, want);
        if (running) {
          if (frame != g->next && frame + 1u != g->next)
            FAIL("(%u,%u) batch frame %u after %u", x, y, frame, g->next);
          g->next = frame + 1u;
        }
      } else if (!p->active) {
        if (code != EPD_CODE_HOLD)
          FAIL("(%u,%u) value %u drove %u without a plan", x, y, landed[y][x], code);
      } else if (!p->tainted) {
        if ((int32_t)(time - p->first) >= 0 && (int32_t)(p->end - time) > 0) {
          if (code != expected(p, time))
            FAIL("(%u,%u) drove %u, wanted %u, %u frames left", x, y, code, expected(p, time),
                 p->end - time);
          p->driven = code != EPD_CODE_HOLD;
          p->got += code != EPD_CODE_HOLD;
        } else if (code != EPD_CODE_HOLD) {
          if ((int32_t)(time - p->first) >= 0 || code != EPD_CODE_BLACK || !p->white)
            FAIL("(%u,%u) drove %u outside its plan", x, y, code);
          ++seen.early;
        }
      }
    }
    if (code == EPD_CODE_BLACK)
      ink[y][x] = fmax(0.0, ink[y][x] - 1.0 / wave.black);
    else if (code == EPD_CODE_WHITE)
      ink[y][x] = fmin(1.0, ink[y][x] + 1.0 / wave.white);
  }
}

static void close_ended(void) {
  const uint32_t time = epd_stream_time();
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x) {
      plan *const p = &plans[y][x];
      if (!p->active || (int32_t)(p->end - time) > 0)
        continue;
      if (p->tainted)
        ++seen.tainted;
      else if (p->got != p->want)
        FAIL("(%u,%u) got %u of %u frames", x, y, p->got, p->want);
      else
        ++seen.done;
      p->active = false;
    }
}

static void take_table(void) { memcpy(table, epd_stream_lut(), sizeof(table)); }

static void end_of_frame(void) {
  const bool ok = !chance(cfg.fail);
  ++frame_number;
  slot = 0;
  in_interrupt = true;
  if (cfg.aborts && chance(0.01)) {
    /* The scan stops for good, as after a power fault. The pixels of this
     * frame count as driven; the same frame is scanned again later. */
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x)
        if (plans[y][x].active && plans[y][x].driven)
          ++plans[y][x].want;
    ++seen.aborts;
    epd_stream_abort();
    scanning = false;
    start_in = (long)below(3000);
    in_interrupt = false;
    return;
  }
  if (!ok) {
    ++seen.repeats;
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x)
        if (plans[y][x].active && plans[y][x].driven && !stalled)
          ++plans[y][x].want;
  }
  switch (epd_stream_frame_done(ok)) {
  case EPD_FRAME_STOP:
    scanning = false;
    stalled = false;
    close_ended();
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x)
        if (plans[y][x].active || (grays[y][x].active && batch_known &&
                                   grays[y][x].next != drive_frames && grays[y][x].next != 0u))
          FAIL("(%u,%u) the scan stopped before its last frame", x, y);
    break;
  case EPD_FRAME_NEXT:
    stalled = false;
    take_table();
    close_ended();
    break;
  case EPD_FRAME_REPEAT:
    break;
  case EPD_FRAME_STALL:
    stalled = true;
    ++seen.stalls;
    break;
  }
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      plans[y][x].driven = false;
  in_interrupt = false;
  retire_due = true;
  retire_in = below(cfg.retire_wait + 1u);
}

/* Let `slots` rows pass. */
static void pass(unsigned slots) {
  if (in_interrupt)
    return;
  while (slots-- > 0u) {
    if (retire_in > 0u)
      --retire_in;
    if (!scanning) {
      if (start_in > 0)
        --start_in;
      else if (start_in == 0) {
        start_in = -1;
        in_interrupt = true;
        if (epd_stream_begin()) {
          scanning = true;
          slot = 0;
          take_table();
          close_ended();
        }
        in_interrupt = false;
      }
      continue;
    }
    if (slot < H)
      fetch(slot);
    if (++slot == SLOTS)
      end_of_frame();
  }
}

static unsigned preemption(void) {
  unsigned slots = 0;
  if (chance(cfg.short_preempt))
    slots += 1u + below(6);
  if (chance(cfg.long_preempt))
    slots += 1u + below(SLOTS * 8 / 5);
  return slots;
}

/* ---- Port ----------------------------------------------------------------- */

static void retire(void) {
  if (!retire_due || retire_in > 0u || locked || retiring || in_interrupt)
    return;
  if (frame_number >= cfg.starve_from && frame_number < cfg.starve_to)
    return;
  retiring = true;
  retire_due = epd_stream_retire(cfg.budget);
  if (scanning || !retire_due)
    retire_due = false; /* the next frame wakes it again */
  retiring = false;
}

uint32_t epd_port_mask(void) { return 0; }
void epd_port_unmask(uint32_t level) {
  (void)level;
  pass(preemption());
}
void epd_port_lock(void) {
  if (!retiring) {
    const bool op = in_op;
    in_op = false;
    retire();
    pass(preemption());
    retire();
    in_op = op;
  }
  if (locked)
    FAIL("lock taken twice");
  locked = true;
}
void epd_port_unlock(void) {
  locked = false;
  if (!in_op)
    return;
  /* The core accepted the write: every pixel it sent caught its first frame. */
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      if (plans[y][x].active && plans[y][x].tainted)
        FAIL("(%u,%u) accepted a late write", x, y);
}
void epd_port_start(void) {
  if (!scanning && start_in < 0)
    start_in = (long)below(chance(0.5) ? 4u : 3000u);
}
void epd_port_issued(uint32_t first, int forced) {
  issued_first = first;
  issued_forced = forced != 0;
}
void epd_port_batch(uint32_t first) {
  batch_first = first;
  batch_known = true;
}

static void land(unsigned x, unsigned y) {
  const uint8_t value = state[y * EPD_WIDTH + x];
  const uint32_t time = epd_stream_time();
  plan *const p = &plans[y][x];
  gray_plan *const g = &grays[y][x];
  /* A late pre-pulse drive reissued two frames later ends at the same frame:
   * the byte stays and its plan starts over. */
  const bool again = in_op && issued_forced && value < EPD_CONVERGE && p->active && p->tainted &&
                     p->first != issued_first && value % EPD_RING == p->end % EPD_RING;
  if (value == landed[y][x] && !again)
    return;
  landed[y][x] = value;
  if (value < EPD_CONVERGE) {
    const bool white = value >= EPD_TAG_WHITE;
    const uint32_t end = value % EPD_RING;
    const uint32_t left = (end + EPD_RING - issued_first % EPD_RING) % EPD_RING;
    const uint32_t frames = white ? wave.white : wave.black;
    if (retiring)
      FAIL("(%u,%u) retiring wrote a tag", x, y);
    if (left != frames && !(white && !issued_forced && left == frames + wave.pre))
      FAIL("(%u,%u) tag spans %u frames", x, y, left);
    if (white && left == frames && !issued_forced && !p->active && !g->active &&
        ink[y][x] < 1e-9 && time - p->end > 8u && landed[y][x] != 0u && p->end != 0u &&
        !p->white && (int32_t)(issued_first - p->end) > (int32_t)wave.delay_max + 2)
      FAIL("(%u,%u) left the black rail without a pre-pulse", x, y);
    if (left == wave.white + wave.pre && white && p->active && p->end != issued_first - 1u &&
        (int32_t)(p->end - time) > 0)
      FAIL("(%u,%u) a pre-pulse extends a running drive", x, y);
    const bool in_time = (int32_t)(issued_first - time) > 0 || !scanning ||
                         (issued_first == time && !stalled && y >= slot);
    if (g->active)
      ++seen.gray_cut;
    g->active = false;
    *p = (plan){.active = true, .tainted = !in_time, .white = white,
                .first = issued_first, .end = issued_first + left, .want = left};
    seen.late += !in_time;
  } else if (value < EPD_REST) {
    if (p->active)
      FAIL("(%u,%u) convergence code over a running drive", x, y);
    const uint8_t code = (uint8_t)(value - EPD_CONVERGE);
    if (code >= EPD_CONVERGE_CODES)
      FAIL("(%u,%u) unused value %u", x, y, value);
    if ((code >= EPD_CONVERGE_LEVELS) != (ink[y][x] > 0.5))
      FAIL("(%u,%u) convergence from the wrong rail", x, y);
    *g = (gray_plan){.active = true, .code = code,
                     .level = (uint8_t)(code % EPD_CONVERGE_LEVELS + 1u)};
  } else if (g->active) {
    if (value != EPD_REST + g->level)
      FAIL("(%u,%u) settled at %u, wanted gray %u", x, y, value, g->level);
    if (g->next != drive_frames)
      FAIL("(%u,%u) settled after %u of %u batch frames", x, y, g->next, drive_frames);
    g->active = false;
    ink[y][x] = g->level / 15.0;
    ++seen.grays_done;
  } else {
    if (value != EPD_REST_BLACK && value != EPD_REST_WHITE)
      FAIL("(%u,%u) rests at %u without a batch", x, y, value);
    if (p->active)
      FAIL("(%u,%u) retired with %d frames left", x, y, (int)(p->end - time));
    if (p->white != (value == EPD_REST_WHITE))
      FAIL("(%u,%u) retired to the wrong rail", x, y);
  }
}

void epd_port_clean(const uint8_t *data, size_t stride, uint32_t rows) {
  const size_t offset = (size_t)(data - state);
  const unsigned x0 = (unsigned)(offset % EPD_WIDTH), y0 = (unsigned)(offset / EPD_WIDTH);
  if (stride != EPD_WIDTH)
    FAIL("stride");
  if (x0 >= W || y0 >= H)
    return;
  /* Lines the cache evicts early land before the preemption. */
  for (unsigned y = y0; y < y0 + 32u && y < H; ++y)
    if ((rows >> (y - y0) & 1u) != 0u && chance(cfg.evict))
      for (unsigned x = x0; x < x0 + 32u; ++x)
        land(x, y);
  pass(below(3) + preemption());
  for (unsigned y = y0; y < y0 + 32u && y < H; ++y)
    for (unsigned x = x0; (rows >> (y - y0) & 1u) != 0u && x < x0 + 32u; ++x)
      land(x, y);
  pass(preemption());
}

void epd_port_clean_all(const uint8_t *data, size_t size) {
  (void)data;
  (void)size;
  for (unsigned y = 0; y < H; ++y)
    memcpy(landed[y], state + y * EPD_WIDTH, W);
}

/* ---- Workload ------------------------------------------------------------- */

static unsigned write_block(unsigned column, unsigned row, bool converge) {
  const unsigned first = epd_block_first_row(row), rows = epd_block_row_count(row);
  uint32_t fast[32] = {0};
  uint8_t gray[32 * 32];
  for (unsigned y = 0; y < rows; ++y)
    for (unsigned x = 0; x < 32u; ++x) {
      fast[y] |= (uint32_t)want_fast[first + y][column * 32u + x] << x;
      gray[y * 32u + x] = want_gray[first + y][column * 32u + x];
    }
  if (!cfg.gray && !converge && chance(0.5)) {
    /* Some pixels first, the others with the whole block. */
    uint32_t change[32];
    for (unsigned y = 0; y < 32u; ++y)
      change[y] = rnd() | rnd() << 16;
    in_op = true;
    epd_stream_send(column, row, change, fast);
    in_op = false;
    pass(below(300));
  }
  /* A block without grays at rest needs none from the caller. */
  const bool bare = !converge && !epd_stream_has_gray(column, row) && chance(0.5);
  in_op = true;
  unsigned result = epd_stream_write(column, row, fast, bare ? NULL : gray, converge,
                                     cfg.delays ? below(wave.delay_max + 1u) : 0u);
  in_op = false;
  for (unsigned i = 0; bare && i < rows * 32u; ++i)
    if (gray[i] > 0u && gray[i] < 15u)
      result |= EPD_WANTS_GRAY;
  return result;
}

static void random_rectangle(void) {
  static const unsigned sizes[] = {1, 2, 4, 8, 24, 40, W};
  unsigned w = sizes[below(7)], h = sizes[below(7)];
  if (h > H)
    h = H;
  const unsigned x0 = below(W - w + 1u), y0 = below(H - h + 1u), mode = below(cfg.gray ? 7 : 5);
  const uint32_t salt = rnd();
  for (unsigned y = y0; y < y0 + h; ++y)
    for (unsigned x = x0; x < x0 + w; ++x) {
      uint8_t *const g = &want_gray[y][x], *const f = &want_fast[y][x];
      const uint32_t noise = (x * 73856093u ^ y * 19349663u ^ salt) >> 3;
      switch (mode) {
      case 0: *g = 0; break;
      case 1: *g = 15; break;
      case 2: *g = noise & 1u ? 15 : 0; break;
      case 3: *g = (uint8_t)(15u - *g); break;
      case 4: *g = (x + y + salt) & 1u ? 15 : 0; break;
      case 5: *g = (uint8_t)(noise % 16u); break;
      default: *g = (uint8_t)((x + y) / 8u % 16u); break;
      }
      *f = *g == 0u ? 0u : *g == 15u ? 1u : (uint8_t)(*g * 17u > 32u + (x * 37u + y * 91u) % 192u);
    }
  for (unsigned row = 0; row < BLOCK_ROWS; ++row) {
    const unsigned first = epd_block_first_row(row);
    if (first >= y0 + h || first + epd_block_row_count(row) <= y0)
      continue;
    for (unsigned column = x0 / 32u; column <= (x0 + w - 1u) / 32u; ++column) {
      (void)write_block(column, row, false);
      pass(below(12));
    }
  }
}

static void converge(void) {
  if (!epd_stream_converge_open())
    return;
  if (!epd_stream_converge_idle() && batch_known) {
    batch_known = false;
    drive_frames = 1u + below(40);
    for (unsigned frame = 0; frame < drive_frames; ++frame)
      for (unsigned code = 0; code < EPD_CONVERGE_CODES; ++code)
        drive[frame][code] = (uint8_t)below(3);
  }
  for (unsigned row = 0; row < BLOCK_ROWS; ++row)
    for (unsigned column = 0; column < COLUMNS; ++column)
      if (!epd_stream_block_busy(column, row) && chance(0.9))
        (void)write_block(column, row, true);
  epd_stream_converge_run(drive, drive_frames);
}

static void settle(unsigned frames) {
  for (unsigned i = 0; i < frames * 40u; ++i) {
    pass(SLOTS / 40u + 1u);
    retire();
    if (!scanning && !epd_stream_quiet() && start_in < 0 && !retire_due)
      retire_due = true;
  }
}

static void check_rest(void) {
  if (!epd_stream_quiet())
    FAIL("not quiet: scanning %d", scanning);
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x) {
      const uint8_t value = state[y * EPD_WIDTH + x];
      const bool bit = target[y * EPD_BLOCK_COLUMNS + x / 32u] >> (x % 32u) & 1u;
      if (value != landed[y][x])
        FAIL("(%u,%u) %u did not reach memory", x, y, value);
      if (bit != want_fast[y][x])
        FAIL("(%u,%u) target plane", x, y);
      if (value < EPD_REST)
        FAIL("(%u,%u) still holds %u", x, y, value);
      if (value != EPD_REST_BLACK && value != EPD_REST_WHITE) {
        if (value - EPD_REST != want_gray[y][x])
          FAIL("(%u,%u) rests at gray %u, wanted %u", x, y, value - EPD_REST, want_gray[y][x]);
      } else if ((value == EPD_REST_WHITE) != bit) {
        FAIL("(%u,%u) rests at %u against the target", x, y, value);
      } else if (fabs(ink[y][x] - (bit ? 1.0 : 0.0)) > 1e-9) {
        FAIL("(%u,%u) ink at %.3f, wanted %d", x, y, ink[y][x], bit);
      }
    }
}

static void run(unsigned frames, uint64_t seed) {
  seed_state = seed * 0x9e3779b97f4a7c15ull + 1u;
  memset(want_gray, 15, sizeof(want_gray));
  memset(want_fast, 1, sizeof(want_fast));
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      ink[y][x] = 1.0;
  if (cfg.budget == 0u)
    cfg.budget = EPD_BLOCKS;
  batch_known = true;
  drive_frames = 1;
  epd_stream_init(&wave, state, target, 15);
  while (frame_number < frames) {
    pass(1u + below((unsigned)(SLOTS / cfg.density)));
    retire();
    if (cfg.gray && chance(0.12)) {
      if (chance(0.5))
        settle(40);
      converge();
    } else {
      random_rectangle();
    }
  }
  settle(400);
  check_rest();
  if (cfg.gray) {
    /* At rest, one batch brings every pixel to its gray. */
    converge();
    settle(60);
    for (unsigned row = 0; row < BLOCK_ROWS; ++row)
      for (unsigned column = 0; column < COLUMNS; ++column)
        if (chance(1.0) && write_block(column, row, false) & EPD_WANTS_GRAY) {
          converge();
          settle(60);
          converge();
          settle(60);
        }
    check_rest();
    /* Whole-panel waveforms keep every gray. */
    epd_stream_to_pairs();
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x)
        if (state[y * EPD_WIDTH + x] % 17u != 0u)
          FAIL("(%u,%u) pair %u", x, y, state[y * EPD_WIDTH + x]);
    epd_stream_from_pairs();
    check_rest();
  }
  epd_stream_stats stats;
  epd_stream_stats_get(&stats);
  printf("done %lu tainted %lu late %lu early %lu reissued %u stalls %lu repeats %lu aborts %lu "
         "grays %lu cut %lu batches %u retired %u\n",
         seen.done, seen.tainted, seen.late, seen.early, stats.late, seen.stalls, seen.repeats,
         seen.aborts, seen.grays_done, seen.gray_cut, stats.batches, stats.retired);
  if (seen.done < 1000u)
    FAIL("only %lu transitions", seen.done);
}

#define NEED(condition)                                                                            \
  do {                                                                                             \
    if (!(condition))                                                                              \
      FAIL("the scenario did not reach %s", #condition);                                           \
  } while (0)

int main(int argc, char **argv) {
  const char *const name = argc > 1 ? argv[1] : "plain";
  const uint64_t seed = argc > 2 ? strtoull(argv[2], NULL, 10) : 1u;
  const unsigned frames = argc > 3 ? (unsigned)strtoul(argv[3], NULL, 10) : 800u;
  wave = (epd_stream_wave){.black = 12, .white = 14, .pre = 2, .delay_max = 4};
  cfg.short_preempt = 0.05;
  cfg.long_preempt = 0.003;
  cfg.evict = 0.05;
  cfg.density = 1.5;
  if (strcmp(name, "calm") == 0) {
    cfg.short_preempt = cfg.long_preempt = cfg.evict = 0;
  } else if (strcmp(name, "preempted") == 0) {
    cfg.short_preempt = 0.3;
    cfg.long_preempt = 0.05;
    cfg.evict = 0.3;
  } else if (strcmp(name, "delayed") == 0) {
    cfg.delays = true;
  } else if (strcmp(name, "starved") == 0) {
    cfg.starve_from = 300;
    cfg.starve_to = 700;
    cfg.density = 0.4; /* most tags outlive a turn of the ring */
  } else if (strcmp(name, "budget") == 0) {
    cfg.budget = 1;
    cfg.density = 4;
  } else if (strcmp(name, "failing") == 0) {
    cfg.fail = 0.05;
  } else if (strcmp(name, "cold") == 0) {
    wave = (epd_stream_wave){.black = 16, .white = 18, .pre = 2, .delay_max = 4};
    cfg.delays = true;
  } else if (strcmp(name, "overload") == 0) {
    cfg.density = 60;
  } else if (strcmp(name, "idle") == 0) {
    cfg.density = 0.02; /* the scan stops between writes */
  } else if (strcmp(name, "gray") == 0) {
    cfg.gray = true;
  } else if (strcmp(name, "gray-hostile") == 0) {
    cfg.gray = true;
    cfg.fail = 0.03;
    cfg.short_preempt = 0.3;
    cfg.long_preempt = 0.05;
    cfg.evict = 0.3;
    cfg.density = 3;
  } else if (strcmp(name, "aborted") == 0) {
    cfg.gray = true;
    cfg.aborts = true;
  } else if (strcmp(name, "plain") != 0) {
    fprintf(stderr, "unknown scenario %s\n", name);
    return 2;
  }
  run(frames, seed);
  if (strcmp(name, "preempted") == 0 || strcmp(name, "gray-hostile") == 0)
    NEED(seen.late > 0u);
  if (strcmp(name, "starved") == 0)
    NEED(seen.stalls > 0u);
  if (cfg.fail > 0)
    NEED(seen.repeats > 0u);
  if (cfg.aborts)
    NEED(seen.aborts > 0u);
  if (cfg.gray)
    NEED(seen.grays_done > 1000u && seen.gray_cut > 0u);
  return 0;
}
