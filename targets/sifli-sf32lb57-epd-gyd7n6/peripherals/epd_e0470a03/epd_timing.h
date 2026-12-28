/*
 * SPDX-FileCopyrightText: 2026 SiFli Technologies(Nanjing) Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* TCON and PTM1 timing of the E0470A03 panel. PTM1 core 0 starts each LCDC1
 * scan and generates SPV; core 1 generates XLE against CKV.
 *
 * Changed from epd_e0470a03_timing.{h,c} of OpenSiFli/SiFli-EPD-Platform: the
 * scan starts from epd_timing_launch instead of a hook in a forked HAL. */
#ifndef EPD_TIMING_H
#define EPD_TIMING_H

#include <stdbool.h>
#include <stdint.h>

#include "bf0_hal.h"

/* LEL source clocks: 408 per line, 689 lines, 85.38 Hz. */
#define EPD_TIMING_LEL 20u

extern const LCDC_InitTypeDef epd_timing_lcdc_config;

/* Claims PTM1 and connects PA25, PA40 and PA41. */
bool epd_timing_prepare(void);
/* From the frame interrupt or with the scan stopped: arm, then launch. */
bool epd_timing_arm(void);
void epd_timing_launch(void);
/* After end of frame: did both PTM programs run to their ends? */
bool epd_timing_complete(void);
void epd_timing_stop(void);
void epd_timing_release(void);

#endif
