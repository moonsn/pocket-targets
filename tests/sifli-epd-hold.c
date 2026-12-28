/* SPDX-License-Identifier: MIT */
/* Host test of targets/sifli-sf32lb57-epd-gyd7n6/host/epd_hold.c on the real
 * streaming core. The ink follows its drive in two first-order steps, fitted to
 * a photo of a 56-pixel disc that moved by 8 pixels a frame: each frame left a
 * step in its borders. Ink is nearly black after half of its drive. The
 * application draws at 60 Hz, up to 4 ms late, and the panel scans every
 * 11.73 ms. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "epd_hold.h"
#include "epd_stream.h"
#include "epd_stream_port.h"

#define FAIL(...)                                                                                  \
  do {                                                                                             \
    printf(__VA_ARGS__);                                                                           \
    printf("\n");                                                                                  \
    exit(1);                                                                                       \
  } while (0)
#define CHECK(condition, ...)                                                                      \
  do {                                                                                             \
    if (!(condition))                                                                              \
      FAIL(__VA_ARGS__);                                                                           \
  } while (0)

enum { COLUMNS = 20, ROWS = 3, W = COLUMNS * 32, H = 12 + 2 * 32 };
enum { AREA = 1, INK = 0 };

static uint8_t state[EPD_PIXELS] __attribute__((aligned(64)));
static uint32_t target[EPD_HEIGHT * EPD_BLOCK_COLUMNS];
static epd_hold_block hold[ROWS * COLUMNS];
static bool holding[ROWS * COLUMNS];
static double pull[H][W], ink[H][W]; /* 1 is white */
static uint8_t want[H][W], kind[H][W];
static double app_ms, scan_ms;
static unsigned frames_drawn;
static bool scanning, enabled;

uint32_t epd_port_mask(void) { return 0; }
void epd_port_unmask(uint32_t level) { (void)level; }
void epd_port_lock(void) {}
void epd_port_unlock(void) {}
void epd_port_clean(const uint8_t *data, size_t stride, uint32_t rows) {
  (void)data;
  (void)stride;
  (void)rows;
}
void epd_port_clean_all(const uint8_t *data, size_t size) {
  (void)data;
  (void)size;
}
void epd_port_start(void) {}
void epd_port_issued(uint32_t first, int forced) {
  (void)first;
  (void)forced;
}
void epd_port_batch(uint32_t first) { (void)first; }

static uint32_t tick(void) { return (uint32_t)(app_ms / EPD_HOLD_TICK_MS); }

static void scan(void) {
  if (!scanning)
    scanning = epd_stream_begin();
  if (!scanning)
    return;
  const uint32_t *const lut = epd_stream_lut();
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x) {
      const uint32_t code = lut[state[y * EPD_WIDTH + x]] & 3u;
      if (code == EPD_CODE_BLACK) {
        pull[y][x] -= 0.75 * pull[y][x];
        ink[y][x] += 0.45 * (pull[y][x] - ink[y][x]);
      } else if (code == EPD_CODE_WHITE) {
        pull[y][x] += 0.3 * (1.0 - pull[y][x]);
        ink[y][x] += 0.425 * (pull[y][x] - ink[y][x]);
      }
    }
  scanning = epd_stream_frame_done(true) != EPD_FRAME_STOP;
  (void)epd_stream_retire(32);
}

/* One frame of the application, as epd_display.c does it, then the scans until
 * the next one. */
static void frame(void) {
  for (unsigned block = 0; block < ROWS * COLUMNS; ++block) {
    const unsigned row = block / COLUMNS, column = block % COLUMNS;
    const unsigned first = epd_block_first_row(row), rows = epd_block_row_count(row);
    uint32_t fast[32] = {0}, area[32] = {0}, change[32];
    static uint8_t gray[32 * 32];
    for (unsigned y = 0; y < rows; ++y)
      for (unsigned x = 0; x < 32u; ++x) {
        fast[y] |= (uint32_t)want[first + y][column * 32u + x] << x;
        area[y] |= (uint32_t)kind[first + y][column * 32u + x] << x;
        gray[y * 32u + x] = want[first + y][column * 32u + x] != 0u ? 15 : 0;
      }
    if (enabled)
      holding[block] = epd_hold_draw(&hold[block], rows, fast, area, tick());
    (void)epd_stream_write(column, row, fast, gray, false, 0);
    if (holding[block] && epd_hold_release(&hold[block], rows, change, fast, tick(), &holding[block]))
      epd_stream_send(column, row, change, fast);
    (void)epd_hold_settle(&hold[block], rows, tick());
  }
  ++frames_drawn;
  app_ms = frames_drawn * 1000.0 / 60.0 + frames_drawn * 7u % 5u;
  for (; scan_ms < app_ms; scan_ms += 11.73)
    scan();
}

static void start(bool with_hold, uint8_t background) {
  static const epd_stream_wave wave = {.black = 12, .white = 14, .pre = 2, .delay_max = 4};
  epd_stream_init(&wave, state, target, 15);
  epd_hold_init(hold, ROWS * COLUMNS);
  memset(holding, 0, sizeof(holding));
  enabled = with_hold;
  app_ms = scan_ms = 0;
  frames_drawn = 0;
  scanning = false;
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      pull[y][x] = ink[y][x] = 1.0;
  memset(want, background, sizeof(want));
  memset(kind, AREA, sizeof(kind));
  for (unsigned i = 0; i < 200u; ++i)
    frame();
}

static void check_rest(void) {
  for (unsigned i = 0; i < 40u; ++i)
    frame();
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      CHECK(fabs(ink[y][x] - want[y][x]) < 0.02, "(%u,%u) rests at %.2f, wanted %u", x, y,
            ink[y][x], want[y][x]);
}

/* ---- A disc that bounces between two ends --------------------------------- */

enum { SIZE = 56, TOP = 10, TRAVEL = 524 };

static bool disc(unsigned x, unsigned y, double at, double size) {
  const double dx = x + 0.5 - (at + 8 + SIZE / 2.0), dy = y + 0.5 - (TOP + SIZE / 2.0);
  return dx * dx + dy * dy < size * size / 4.0;
}

typedef struct {
  double length;    /* pixels past half of the color on the middle line, on its way */
  double way, turn; /* mean color of the SIZE strongest of them */
} look;

static int stronger(const void *a, const void *b) {
  const double x = *(const double *)a, y = *(const double *)b;
  return x < y ? 1 : x > y ? -1 : 0;
}

static look bounce(bool with_hold, uint8_t color, double step) {
  start(with_hold, (uint8_t)!color);
  const unsigned crossing = (unsigned)ceil(TRAVEL / step), frames = crossing * 3u;
  look out = {0};
  unsigned count = 0;
  double at = 0;
  for (unsigned f = 0; f < frames; ++f) {
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x)
        want[y][x] = disc(x, y, at, SIZE) ? color : (uint8_t)!color;
    frame();
    double line[W], mean = 0;
    unsigned length = 0;
    for (unsigned x = 0; x < W; ++x) {
      const double value = ink[TOP + SIZE / 2][x];
      line[x] = color != 0u ? value : 1.0 - value;
      length += line[x] > 0.5;
    }
    qsort(line, W, sizeof(line[0]), stronger);
    for (unsigned x = 0; x < SIZE; ++x)
      mean += line[x] / SIZE;
    if (f >= crossing && at > 200 && at < TRAVEL - 200) {
      out.length += length;
      out.way += mean;
      ++count;
    } else if (f >= crossing) {
      out.turn = fmax(out.turn, mean);
    }
    if (at + step <= 0 || at + step >= TRAVEL)
      step = -step;
    at = fmin(fmax(at + step, 0), TRAVEL);
  }
  out.length /= count;
  out.way /= count;
  printf("%s disc, %3.0f px/s, hold %d: %3.0f px long, color %.3f on its way, %.3f at the turn\n",
         color != 0u ? "white" : "black", fabs(step) * 60, with_hold, out.length, out.way,
         out.turn);
  check_rest();
  return out;
}

/* ---- Text ------------------------------------------------------------------- */

/* Six pixels wide strokes that scroll: held, they would run together. */
static void text(void) {
  start(true, 1);
  for (unsigned f = 0; f < 200u; ++f) {
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x) {
        want[y][x] = (x + f * 4u) % 24u >= 6u;
        kind[y][x] = want[y][x] != 0u ? AREA : INK;
      }
    frame();
    for (unsigned block = 0; block < ROWS * COLUMNS; ++block)
      CHECK(!holding[block], "frame %u: text is held in block %u", f, block);
  }
  check_rest();
}

/* ---- Random drawing ----------------------------------------------------------- */

static unsigned below(unsigned n) { return (unsigned)rand() % n; }

/* Whatever is drawn: a pixel that leaves home changes in the same frame, one
 * that goes home is at most a frame late from black and three from white, and
 * the panel ends at the picture. */
static void hostile(unsigned seed) {
  static unsigned differs[H][W], kept[H][W];
  srand(seed);
  start(true, (uint8_t)(seed & 1u));
  memset(differs, 0, sizeof(differs));
  memset(kept, 0, sizeof(kept));
  unsigned long holds = 0;
  for (unsigned f = 0; f < 1500u; ++f) {
    static uint8_t before[H][W];
    memcpy(before, want, sizeof(before));
    for (unsigned n = below(4); n > 0u; --n) {
      const unsigned w = 1u + below(120), h = 1u + below(H), x0 = below(W - w), y0 = below(H - h + 1u);
      const uint8_t color = (uint8_t)below(2), of = (uint8_t)below(4) != 0u ? AREA : INK;
      const bool flip = below(5) == 0u;
      for (unsigned y = y0; y < y0 + h; ++y)
        for (unsigned x = x0; x < x0 + w; ++x) {
          want[y][x] = flip ? (uint8_t)!want[y][x] : color;
          kind[y][x] = of;
        }
    }
    if (below(60) == 0u)
      for (unsigned i = below(160); i > 0u; --i)
        frame();
    frame();
    for (unsigned y = 0; y < H; ++y)
      for (unsigned x = 0; x < W; ++x) {
        const bool sent = target[y * EPD_BLOCK_COLUMNS + x / 32u] >> (x % 32u) & 1u;
        if (sent == (want[y][x] != 0u)) {
          differs[y][x] = 0;
          continue;
        }
        holds += differs[y][x] == 0u;
        /* The wait begins again when the pixel is visited in between. */
        differs[y][x] = want[y][x] != before[y][x] ? 1u : differs[y][x] + 1u;
        CHECK(differs[y][x] <= (sent ? 3u : 1u), "seed %u frame %u: (%u,%u) waits %u frames", seed, f, x, y,
              differs[y][x]);
      }
  }
  CHECK(holds > 10000u, "seed %u: only %lu waits", seed, holds);
  check_rest();
}

/* A change that stays is never late, nor is the way back after a second. */
static void still(void) {
  start(true, 1);
  for (unsigned round = 0; round < 4u; ++round) {
    memset(want, (int)(round & 1u), sizeof(want));
    frame();
    for (unsigned i = 0; i < 38u; ++i)
      for (unsigned y = 0; y < H; ++y)
        CHECK(i >= COLUMNS || target[y * EPD_BLOCK_COLUMNS + i] == (round & 1u ? UINT32_MAX : 0u),
              "round %u waits", round);
    for (unsigned i = 0; i < 140u; ++i)
      frame();
  }
  check_rest();
}

int main(void) {
  for (uint8_t color = 0; color < 2u; ++color) {
    /* Faster than the ink. Black grows by one step; white, which the ink makes
     * too short, gets its length back. */
    const look plain = bounce(false, color, 8), held = bounce(true, color, 8);
    CHECK(plain.turn - plain.way > 0.04, "the test shows no problem");
    CHECK(held.turn - held.way < 0.75 * (plain.turn - plain.way), "the disc changes its color");
    CHECK(held.length < (color != 0u ? SIZE + 9.0 : plain.length + 9.0), "the disc grows");
    /* A drive that ends in time needs no help. */
    const look slow = bounce(false, color, 4), same = bounce(true, color, 4);
    CHECK(same.length < slow.length + 5.0, "the slow disc grows");
    CHECK(same.way >= slow.way - 1e-9, "the slow disc loses color");
  }
  text();
  still();
  for (unsigned seed = 1; seed <= 4u; ++seed)
    hostile(seed);
  printf("done\n");
  return 0;
}
