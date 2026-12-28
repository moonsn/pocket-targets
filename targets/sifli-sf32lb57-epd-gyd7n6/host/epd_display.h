/* SPDX-License-Identifier: MIT */
/* PocketJS display output for the E0470A03 panel: 684x1216 portrait pixels in
 * Gray8Class. A change is driven to black or white within a scan frame; a block
 * that has been still for a second then converges to its 16-level gray.
 *
 *   epd_display_init();
 *   for (;;) {
 *     pocket_runtime_advance(runtime);
 *     if (epd_display_ready()) {
 *       pocket_runtime_present(runtime);
 *       epd_display_presented();
 *     } else {
 *       pocket_runtime_skip_presentation(runtime);
 *     }
 *   }
 *
 * All calls belong on the thread that runs the runtime. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pocket_drivers.h"

#define EPD_DISPLAY_WIDTH 684u
#define EPD_DISPLAY_HEIGHT 1216u
/* Rows of a strip, and pocket_runtime_config.frame_buffer_budget for them. */
#define EPD_DISPLAY_STRIP_ROWS 32u
#define EPD_DISPLAY_STRIP_BYTES (EPD_DISPLAY_WIDTH * 2u * EPD_DISPLAY_STRIP_ROWS)

typedef struct {
  uint32_t flushes;      /* strips */
  uint32_t blocks;       /* 32x32 blocks converted */
  uint32_t tone_cycles;  /* DWT cycles in the conversion, wrapping */
  uint32_t write_cycles; /* and in the streaming core */
  uint32_t moves;        /* frames that moved content */
  uint32_t moved;        /* blocks sent after a move, without being drawn */
  uint32_t move_cycles;  /* and the cycles for them outside the streaming core */
  uint32_t waiting;      /* blocks that are not at their gray */
  uint32_t batches;      /* convergence batches */
} epd_display_stats;

/* Starts the panel, which clears itself to white in about 0.5 s. */
bool epd_display_init(void);
/* False while the panel clears itself or runs a full refresh. */
bool epd_display_ready(void);
/* After each present: starts the convergence the present prepared, and a full
 * refresh when ghosting has built up and the screen is still. */
void epd_display_presented(void);
/* Drive every pixel through the panel's full waveform, about 0.6 s, as soon as
 * the running changes end. */
void epd_display_refresh(void);
void epd_display_stats_get(epd_display_stats *out);

const pocket_display_output_v1 *epd_display_vtable(void);
