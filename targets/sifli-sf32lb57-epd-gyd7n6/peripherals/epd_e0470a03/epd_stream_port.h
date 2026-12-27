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
/* Make `rows` runs of 32 bytes, `stride` bytes apart, visible to the
 * controller. */
void epd_port_clean(const uint8_t *data, size_t stride, unsigned rows);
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

extern struct rt_mutex epd_port_mutex;
void epd_port_start(void);

static inline uint32_t epd_port_mask(void) { return (uint32_t)rt_hw_interrupt_disable(); }
static inline void epd_port_unmask(uint32_t level) { rt_hw_interrupt_enable((rt_base_t)level); }
static inline void epd_port_lock(void) { rt_mutex_take(&epd_port_mutex, RT_WAITING_FOREVER); }
static inline void epd_port_unlock(void) { rt_mutex_release(&epd_port_mutex); }

static inline void epd_port_clean(const uint8_t *data, size_t stride, unsigned rows) {
  /* The state buffer is 64-byte aligned and a run is one cache line. */
  __DSB();
  for (unsigned row = 0; row < rows; ++row, data += stride)
    SCB->DCCMVAC = (uint32_t)data;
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
