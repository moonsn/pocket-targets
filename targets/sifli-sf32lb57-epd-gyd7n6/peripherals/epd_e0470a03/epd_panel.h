/* SPDX-License-Identifier: MIT */
/* Scan engine of the E0470A03 panel: high-voltage power, frame timing, the
 * lookup table of every frame, and the thread that retires ended drives. It
 * scans while the streaming core has pixels to drive and powers the panel down
 * after a keep-alive. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "epd_stream.h"

typedef struct {
  uint16_t vcom_mv;      /* panel VCOM below ground */
  int8_t celsius;        /* temperature the waveforms are chosen for */
  uint32_t keep_alive_ms; /* rails stay up this long after the last frame */
} epd_panel_config;

typedef enum {
  EPD_PANEL_OFF,      /* not started */
  EPD_PANEL_CLEARING, /* the first full-panel clear runs */
  EPD_PANEL_READY,
  EPD_PANEL_REFRESHING, /* a full refresh waits for quiet or runs */
  EPD_PANEL_FAULT,      /* the PMIC or the scan failed; retried every second */
} epd_panel_state;

typedef struct {
  uint32_t failed_frames; /* overflow or timing errors, repeated */
  uint32_t overflows;
  uint32_t power_ups, power_faults, scan_faults;
  uint32_t refreshes;
  uint32_t interrupt_cycles_max; /* DWT cycles of one frame interrupt */
  uint32_t retire_cycles_max;
  uint32_t retire_cycles; /* in total, wrapping */
  uint32_t period_cycles; /* between the last two frame ends of a scan */
  uint32_t power_up_cycles; /* the last time the rails came up */
} epd_panel_stats;

/* Initializes the PMIC and LCDC1 and starts the thread, which clears the panel
 * to white. False when the hardware does not answer. */
bool epd_panel_start(const epd_panel_config *config);
epd_panel_state epd_panel_status(void);
/* Drive all pixels through the vendor's GC16 waveform to the gray they rest
 * at. It starts once the streaming core is quiet; nothing may be written until
 * epd_panel_status returns to EPD_PANEL_READY. */
void epd_panel_refresh(void);
/* Codes of a convergence batch and their frame count; 0 before the panel is
 * ready. */
const uint8_t (*epd_panel_converge_drive(uint32_t *frames))[EPD_CONVERGE_CODES];
void epd_panel_stats_get(epd_panel_stats *out);
