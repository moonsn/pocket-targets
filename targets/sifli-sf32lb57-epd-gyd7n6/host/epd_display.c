/* SPDX-License-Identifier: MIT */
#include "epd_display.h"

#include <rtthread.h>
#include <string.h>

#include "bf0_hal.h"
#include "epd_hold.h"
#include "epd_panel.h"
#include "epd_stream.h"
#include "epd_tone.h"
#include "mem_section.h"
#include "rtconfig.h"

#ifndef POCKET_PIXEL_FORMAT_GRAY8_CLASS
#error "This PocketJS has no Gray8Class render target; see targets/sifli-sf32lb57-epd-gyd7n6/README.md"
#endif

_Static_assert(EPD_TONE_AREA == POCKET_PIXEL_CLASS_TONE &&
                   EPD_TONE_EDGE == POCKET_PIXEL_CLASS_EDGE &&
                   EPD_TONE_DARK_INK == POCKET_PIXEL_CLASS_DARK_INK &&
                   EPD_TONE_LIGHT_INK == POCKET_PIXEL_CLASS_LIGHT_INK,
               "pixel classes");
_Static_assert(EPD_DISPLAY_WIDTH == EPD_HEIGHT && EPD_DISPLAY_HEIGHT == EPD_WIDTH &&
                   EPD_DISPLAY_STRIP_ROWS == EPD_BLOCK && EPD_TONE_SIDE == EPD_BLOCK &&
                   EPD_HOLD_SIDE == EPD_BLOCK,
               "the screen is the panel turned by 90 degrees");

/* A block converges when it has not changed for this long. */
#define STILL_MS 1000u
/* A full refresh clears ghosting after this many screens of changed pixels,
 * when the screen has been still for REFRESH_STILL_MS. */
#define REFRESH_SCREENS 12u
#define REFRESH_STILL_MS 5000u
/* Rails stay up between changes: powering up delays a change by 53 ms. */
#define KEEP_ALIVE_MS 3000u
#define PANEL_CELSIUS 22

#define STRIPS EPD_BLOCK_COLUMNS /* of the screen, top to bottom */
#define COLUMNS EPD_BLOCK_ROWS   /* blocks across a strip, left to right */
#define MAX_RECTS 4u

/* Column c of the screen's blocks is gate block row 21 - c. */
static inline unsigned gate_block(unsigned column) { return COLUMNS - 1u - column; }
/* The last column is narrower. */
static inline unsigned block_width(unsigned column) {
  const unsigned x = column * EPD_BLOCK;
  return EPD_DISPLAY_WIDTH - x < EPD_BLOCK ? EPD_DISPLAY_WIDTH - x : EPD_BLOCK;
}

static uint8_t strip[EPD_DISPLAY_STRIP_BYTES] __attribute__((aligned(4)));
static pocket_rect strip_region;
static pocket_surface strip_surface;

static uint32_t wants[STRIPS];    /* bit c: the block is not at its gray */
static uint32_t selected[STRIPS]; /* blocks of the open convergence batch */
static rt_tick_t changed[STRIPS][COLUMNS];
static rt_tick_t last_change;
/* 1.3 MB, which only the CPU reads. */
L2_NON_RET_BSS_SECT(epd_hold, static epd_hold_block hold[STRIPS * COLUMNS]);
static uint32_t holding[STRIPS]; /* bit c: the block holds pixels */
static uint32_t settled_at, settled;
static uint32_t frame_tick; /* the same for every block of a frame */
static bool converging;
static uint64_t refreshed_at, next_token;
static epd_display_stats stats;

/* ---- Strips ----------------------------------------------------------------- */

static int32_t descriptor(void *context, pocket_display_descriptor *out) {
  (void)context;
  if (out == NULL || out->struct_size < sizeof(*out))
    return POCKET_STATUS_INVALID;
  *out = (pocket_display_descriptor){
      .struct_size = sizeof(*out),
      .role = POCKET_DISPLAY_ROLE_PRIMARY,
      .width = EPD_DISPLAY_WIDTH,
      .height = EPD_DISPLAY_HEIGHT,
      .pixel_format = POCKET_PIXEL_FORMAT_GRAY8_CLASS,
      .stride_bytes = EPD_DISPLAY_WIDTH * 2u,
      .target_kind = POCKET_TARGET_CPU_VISIBLE,
      .flags = POCKET_DISPLAY_FRAME_STORAGE | POCKET_DISPLAY_PARTIAL_REFRESH,
      /* Damage covers whole blocks: the streaming core writes them. */
      .refresh_width = EPD_BLOCK,
      .refresh_height = EPD_BLOCK,
      .window_x_alignment = EPD_BLOCK,
      .window_y_alignment = EPD_BLOCK,
      .vsync_source = POCKET_VSYNC_NONE};
  return POCKET_STATUS_OK;
}

static int32_t identity(void *context, pocket_buffer_identity *out) {
  (void)context;
  if (out == NULL || out->struct_size < sizeof(*out))
    return POCKET_STATUS_INVALID;
  *out = (pocket_buffer_identity){.struct_size = sizeof(*out), .buffer = 1, .generation = 1};
  return POCKET_STATUS_OK;
}

static int32_t acquire(void *context, const pocket_rect *region, pocket_target *out) {
  (void)context;
  if (region == NULL || region->struct_size < sizeof(*region) || out == NULL ||
      out->struct_size < sizeof(*out) || region->x != 0u || region->width != EPD_DISPLAY_WIDTH ||
      region->height == 0u || region->height > EPD_DISPLAY_STRIP_ROWS ||
      region->y % EPD_BLOCK != 0u || region->y >= EPD_DISPLAY_HEIGHT)
    return POCKET_STATUS_INVALID;
  strip_region = (pocket_rect){.struct_size = sizeof(strip_region),
                               .x = 0,
                               .y = region->y,
                               .width = region->width,
                               .height = region->height};
  strip_surface = (pocket_surface){.struct_size = sizeof(strip_surface),
                                   .pixels = strip,
                                   .byte_length = region->height * EPD_DISPLAY_WIDTH * 2u,
                                   .region = &strip_region,
                                   .stride_bytes = EPD_DISPLAY_WIDTH * 2u,
                                   .pixel_format = POCKET_PIXEL_FORMAT_GRAY8_CLASS};
  *out = (pocket_target){.struct_size = sizeof(*out),
                         .kind = POCKET_TARGET_CPU_VISIBLE,
                         .region = &strip_region,
                         .pixel_format = POCKET_PIXEL_FORMAT_GRAY8_CLASS,
                         .surface = &strip_surface};
  return POCKET_STATUS_OK;
}

static uint32_t hold_tick(void) {
  return (uint32_t)((uint64_t)rt_tick_get() * 1000u / RT_TICK_PER_SECOND / EPD_HOLD_TICK_MS);
}

static void write_block(unsigned row, unsigned column) {
  static uint32_t fast[EPD_BLOCK], area[EPD_BLOCK];
  static uint8_t gray[EPD_BLOCK * EPD_BLOCK];
  const unsigned x = column * EPD_BLOCK;
  const unsigned width = block_width(column);
  const uint32_t started = HAL_DBG_DWT_GetCycles();
  epd_tone_block(strip + 2u * x, EPD_DISPLAY_WIDTH * 2u, width, fast, gray, area);
  if (epd_hold_draw(&hold[row * COLUMNS + column], width, fast, area, frame_tick))
    holding[row] |= 1u << column;
  else
    holding[row] &= ~(1u << column);
  const uint32_t converted = HAL_DBG_DWT_GetCycles();
  const bool converge = converging && (selected[row] >> column & 1u) != 0u;
  const unsigned result = epd_stream_write(row, gate_block(column), fast, gray, converge, 0);
  stats.write_cycles += HAL_DBG_DWT_GetCycles() - converted;
  stats.tone_cycles += converted - started;
  ++stats.blocks;
  if ((result & EPD_WROTE) != 0u)
    changed[row][column] = last_change = rt_tick_get();
  if ((result & EPD_WANTS_GRAY) != 0u)
    wants[row] |= 1u << column;
  else
    wants[row] &= ~(1u << column);
}

/* Pixels a moving shape has left go back to their color. After the frame is
 * drawn: a pixel the shape has come back to stays. */
static void release_held(void) {
  static uint32_t change[EPD_BLOCK], fast[EPD_BLOCK];
  const uint32_t tick = frame_tick;
  for (unsigned row = 0; row < STRIPS; ++row)
    for (uint32_t left = holding[row]; left != 0u; left &= left - 1u) {
      const unsigned column = (unsigned)__builtin_ctz(left);
      bool more;
      if (epd_hold_release(&hold[row * COLUMNS + column], block_width(column), change, fast, tick,
                           &more)) {
        epd_stream_send(row, gate_block(column), change, fast);
        changed[row][column] = last_change = rt_tick_get();
      }
      if (!more)
        holding[row] &= ~(1u << column);
    }
  /* Every block once in 64 ticks. */
  uint32_t due = (tick - settled_at) * (STRIPS * COLUMNS) / 64u;
  if (due == 0u)
    return;
  settled_at = tick;
  if (due > STRIPS * COLUMNS)
    due = STRIPS * COLUMNS;
  for (; due > 0u; --due) {
    epd_hold_settle(&hold[settled], block_width(settled % COLUMNS), tick);
    settled = settled + 1u == STRIPS * COLUMNS ? 0u : settled + 1u;
  }
}

static int32_t flush(void *context, const pocket_rect *regions, size_t count, uint64_t *token) {
  (void)context;
  if (regions == NULL || token == NULL)
    return POCKET_STATUS_INVALID;
  const unsigned row = strip_region.y / EPD_BLOCK;
  uint32_t blocks = 0;
  const pocket_rect *r = regions;
  for (size_t i = 0; i < count; ++i) {
    if (r->struct_size < sizeof(*r) || r->width == 0u || r->width > EPD_DISPLAY_WIDTH ||
        r->x > EPD_DISPLAY_WIDTH - r->width || r->x % EPD_BLOCK != 0u ||
        r->y != strip_region.y || r->height != strip_region.height)
      return POCKET_STATUS_INVALID;
    for (uint32_t x = r->x; x < r->x + r->width; x += EPD_BLOCK)
      blocks |= 1u << (x / EPD_BLOCK);
    r = (const pocket_rect *)(const void *)((const uint8_t *)r + r->struct_size);
  }
  for (unsigned column = 0; column < COLUMNS; ++column)
    if ((blocks >> column & 1u) != 0u)
      write_block(row, column);
  ++stats.flushes;
  *token = ++next_token;
  return POCKET_STATUS_OK;
}

/* The streaming core holds a copy of every pixel when flush returns. */
static int32_t wait(void *context, uint64_t token) {
  (void)context;
  return token == next_token ? POCKET_STATUS_OK : POCKET_STATUS_INVALID;
}

/* ---- Convergence ------------------------------------------------------------- */

typedef struct {
  unsigned top, end, left, right; /* blocks; end and right are exclusive */
} box;

static unsigned area(const box *b) { return (b->end - b->top) * (b->right - b->left); }

static box join(const box *a, const box *b) {
  return (box){.top = a->top < b->top ? a->top : b->top,
               .end = a->end > b->end ? a->end : b->end,
               .left = a->left < b->left ? a->left : b->left,
               .right = a->right > b->right ? a->right : b->right};
}

/* Cover the selected blocks with at most `capacity` boxes. */
static unsigned cover(box *boxes, unsigned capacity) {
  static box runs[STRIPS];
  unsigned count = 0;
  for (unsigned row = 0; row < STRIPS; ++row) {
    if (selected[row] == 0u)
      continue;
    const box next = {.top = row,
                      .end = row + 1u,
                      .left = (unsigned)__builtin_ctz(selected[row]),
                      .right = 32u - (unsigned)__builtin_clz(selected[row])};
    box *const last = count > 0u ? &runs[count - 1u] : NULL;
    if (last != NULL && last->end == row && last->left == next.left && last->right == next.right)
      last->end = row + 1u;
    else
      runs[count++] = next;
  }
  while (count > capacity) {
    unsigned best = 0, least = UINT32_MAX;
    for (unsigned i = 0; i + 1u < count; ++i) {
      const box joined = join(&runs[i], &runs[i + 1u]);
      const unsigned grown = area(&joined) - area(&runs[i]) - area(&runs[i + 1u]);
      if (grown < least) {
        least = grown;
        best = i;
      }
    }
    runs[best] = join(&runs[best], &runs[best + 1u]);
    memmove(&runs[best + 1u], &runs[best + 2u], (count - best - 2u) * sizeof(runs[0]));
    --count;
  }
  memcpy(boxes, runs, count * sizeof(runs[0]));
  return count;
}

/* The runtime asks once per present, before it draws: repaint the blocks that have come to rest
 * on a rail and are not at their gray. */
static int32_t host_damage(void *context, pocket_rect *out, size_t capacity, size_t *count) {
  (void)context;
  if (out == NULL || count == NULL)
    return POCKET_STATUS_INVALID;
  *count = 0;
  frame_tick = hold_tick();
  if (converging || epd_panel_status() != EPD_PANEL_READY || !epd_stream_converge_idle())
    return POCKET_STATUS_OK;
  const rt_tick_t now = rt_tick_get(), still = rt_tick_from_millisecond(STILL_MS);
  bool any = false;
  for (unsigned row = 0; row < STRIPS; ++row) {
    selected[row] = 0;
    for (uint32_t left = wants[row]; left != 0u; left &= left - 1u) {
      const unsigned column = (unsigned)__builtin_ctz(left);
      if ((holding[row] >> column & 1u) != 0u || now - changed[row][column] < still ||
          epd_stream_block_busy(row, gate_block(column)))
        continue;
      selected[row] |= 1u << column;
      any = true;
    }
  }
  if (!any || capacity == 0u || !epd_stream_converge_open())
    return POCKET_STATUS_OK;
  converging = true;
  box boxes[MAX_RECTS];
  const unsigned boxed = cover(boxes, capacity < MAX_RECTS ? (unsigned)capacity : MAX_RECTS);
  for (unsigned i = 0; i < boxed; ++i) {
    const uint32_t right = boxes[i].right * EPD_BLOCK;
    const uint32_t x = boxes[i].left * EPD_BLOCK;
    out[i] = (pocket_rect){.struct_size = sizeof(out[i]),
                           .x = x,
                           .y = boxes[i].top * EPD_BLOCK,
                           .width = (right < EPD_DISPLAY_WIDTH ? right : EPD_DISPLAY_WIDTH) - x,
                           .height = (boxes[i].end - boxes[i].top) * EPD_BLOCK};
  }
  *count = boxed;
  return POCKET_STATUS_OK;
}

/* ---- API ------------------------------------------------------------------------ */

bool epd_display_init(void) {
  const epd_panel_config config = {
      .vcom_mv = EPD_VCOM_MV, .celsius = PANEL_CELSIUS, .keep_alive_ms = KEEP_ALIVE_MS};
  epd_tone_init();
  epd_hold_init(hold, STRIPS * COLUMNS);
  settled_at = frame_tick = hold_tick();
  return epd_panel_start(&config);
}

bool epd_display_ready(void) {
  const epd_panel_state state = epd_panel_status();
  /* Changes made during a fault are driven when the panel recovers. */
  return state == EPD_PANEL_READY || state == EPD_PANEL_FAULT;
}

static uint32_t waiting(void) {
  uint32_t total = 0;
  for (unsigned row = 0; row < STRIPS; ++row)
    total += (uint32_t)__builtin_popcount(wants[row]);
  return total;
}

void epd_display_presented(void) {
  release_held();
  if (converging) {
    uint32_t frames;
    const uint8_t(*const drive)[EPD_CONVERGE_CODES] = epd_panel_converge_drive(&frames);
    epd_stream_converge_run(drive, frames);
    converging = false;
    ++stats.batches;
  }
  if (rt_tick_get() - last_change < rt_tick_from_millisecond(REFRESH_STILL_MS))
    return;
  epd_stream_stats stream;
  epd_stream_stats_get(&stream);
  if (stream.changed - refreshed_at >= (uint64_t)REFRESH_SCREENS * EPD_PIXELS && waiting() == 0u)
    epd_display_refresh();
}

void epd_display_refresh(void) {
  if (epd_panel_status() != EPD_PANEL_READY)
    return;
  epd_stream_stats stream;
  epd_stream_stats_get(&stream);
  refreshed_at = stream.changed;
  epd_panel_refresh();
}

void epd_display_stats_get(epd_display_stats *out) {
  *out = stats;
  out->waiting = waiting();
}

static const pocket_display_output_v1 DISPLAY = {.struct_size = sizeof(DISPLAY),
                                                 .descriptor = descriptor,
                                                 .acquire = acquire,
                                                 .flush = flush,
                                                 .wait = wait,
                                                 .frame_identity = identity,
                                                 .host_damage = host_damage};

const pocket_display_output_v1 *epd_display_vtable(void) { return &DISPLAY; }
