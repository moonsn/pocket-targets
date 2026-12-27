/* SPDX-License-Identifier: MIT */
/* What the streaming core needs from its environment. The host tests define
 * EPD_STREAM_TEST and implement the same functions with an adversarial
 * scheduler. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef EPD_STREAM_TEST

#define EPD_FRAME_CODE(name) name
uint32_t epd_port_mask(void);
void epd_port_unmask(uint32_t level);
void epd_port_lock(void);
void epd_port_unlock(void);
/* Make runs of 32 bytes visible to the controller. Bit r of `rows` is the run
 * r * `stride` bytes after `data`. */
void epd_port_clean(const uint8_t *data, size_t stride, uint32_t rows);
void epd_port_clean_all(const uint8_t *data, size_t size);
/* Ask the scan thread for epd_stream_begin. */
void epd_port_start(void);
/* What the core decided, for the model of the panel. */
void epd_port_issued(uint32_t first_frame, int forced);
void epd_port_batch(uint32_t first_frame);

#else

#include <rthw.h>
#include <rtthread.h>

#include "board.h"
#include "mem_section.h"

/* Code of the frame interrupt and of the per-pixel loops runs from SRAM. */
#define EPD_FRAME_CODE(name) L1_RET_CODE_SECT(epd_stream, name)

void epd_port_start(void);

static inline uint32_t epd_port_mask(void) { return (uint32_t)rt_hw_interrupt_disable(); }
static inline void epd_port_unmask(uint32_t level) { rt_hw_interrupt_enable((rt_base_t)level); }
/* Both threads run on one core and hold the lock for less than 0.2 ms. A mutex
 * would take longer than the shorter ones of the writes. */
static inline void epd_port_lock(void) { rt_enter_critical(); }
static inline void epd_port_unlock(void) { rt_exit_critical(); }

static inline void epd_port_clean(const uint8_t *data, size_t stride, uint32_t rows) {
  /* The state buffer is 64-byte aligned and a run is one cache line. */
  __DSB();
  for (; rows != 0u; rows &= rows - 1u)
    SCB->DCCMVAC = (uint32_t)(data + (unsigned)__builtin_ctz(rows) * stride);
  __DSB();
}

static inline void epd_port_issued(uint32_t first_frame, int forced) {
  (void)first_frame;
  (void)forced;
}
static inline void epd_port_batch(uint32_t first_frame) { (void)first_frame; }

static inline void epd_port_clean_all(const uint8_t *data, size_t size) {
  mpu_dcache_clean((void *)data, size);
}

#endif
