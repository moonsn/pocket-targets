/* SPDX-License-Identifier: MIT */
/* Drive codes from the panel vendor's waveform table. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "epd_stream.h"

typedef enum {
  EPD_WAVEFORM_GC16 = 0, /* 16 grays, drives every pixel */
  EPD_WAVEFORM_DU = 1,
  EPD_WAVEFORM_INIT = 3, /* to white from an unknown image */
  EPD_WAVEFORM_GL16 = 5, /* 16 grays, white stays undriven */
  EPD_WAVEFORM_A2 = 6,
  EPD_WAVEFORM_DU4 = 7,
} epd_waveform_mode;

/* 256 two-bit codes per frame; index old << 4 | new, four per byte. */
#define EPD_WAVEFORM_FRAME_BYTES 64u

bool epd_waveform_init(void);
/* Frames of a mode at a panel temperature, 0 when the table has none. Selects
 * what the two calls below read. */
uint32_t epd_waveform_select(epd_waveform_mode mode, int celsius);
void epd_waveform_frame(uint32_t frame, uint8_t packed[EPD_WAVEFORM_FRAME_BYTES]);
/* The rows "black to gray" and "white to gray" of the selected mode, in the
 * order of the convergence codes. Returns the frames that drive a pixel. */
uint32_t epd_waveform_converge(uint32_t frames, uint8_t (*drive)[EPD_CONVERGE_CODES]);
