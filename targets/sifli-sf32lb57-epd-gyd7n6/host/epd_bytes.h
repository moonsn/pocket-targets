/* SPDX-License-Identifier: MIT */
/* Four bytes at a time, with the DSP extension's instructions where the
 * compiler has them. */
#pragma once
#include <stdint.h>
#include <string.h>

#ifdef __ARM_FEATURE_SIMD32
#include <arm_acle.h>
#endif

#define EPD_REPEAT4(value) ((uint32_t)(value) * 0x01010101u)

static inline uint32_t epd_load4(const uint8_t *bytes) {
  uint32_t word;
  memcpy(&word, bytes, sizeof(word));
  return word;
}
static inline void epd_store4(uint8_t *bytes, uint32_t word) { memcpy(bytes, &word, sizeof(word)); }

/* 0xff in every byte whose bit of `four` is set. */
static inline uint32_t epd_spread4(uint32_t four) {
  return (four * 0x00204081u & 0x01010101u) * 0xffu;
}

/* For each byte: x where a is not below b, else y. */
static inline uint32_t epd_pick4(uint32_t a, uint32_t b, uint32_t x, uint32_t y) {
#ifdef __ARM_FEATURE_SIMD32
  (void)__usub8(a, b);
  return __sel(x, y);
#else
  uint32_t out = 0;
  for (unsigned shift = 0; shift < 32u; shift += 8u)
    out |= ((a >> shift & 0xffu) >= (b >> shift & 0xffu) ? x : y) & 0xffu << shift;
  return out;
#endif
}

/* The four bytes added up. */
static inline uint32_t epd_sum4(uint32_t bytes) {
#ifdef __ARM_FEATURE_SIMD32
  return __usad8(bytes, 0u);
#else
  return (bytes & 0xffu) + (bytes >> 8 & 0xffu) + (bytes >> 16 & 0xffu) + (bytes >> 24);
#endif
}

/* Not zero when a byte of `values` lies in `low`..`high`. */
static inline uint32_t epd_within4(uint32_t values, unsigned low, unsigned high) {
  const uint32_t inside = epd_pick4(values, EPD_REPEAT4(low), 0xffffffffu, 0u);
  return epd_pick4(EPD_REPEAT4(high), values, inside, 0u);
}

/* a - b in each byte. */
static inline uint32_t epd_sub4(uint32_t a, uint32_t b) {
#ifdef __ARM_FEATURE_SIMD32
  return __usub8(a, b);
#else
  return ((a | 0x80808080u) - (b & 0x7f7f7f7fu)) ^ ((a ^ ~b) & 0x80808080u);
#endif
}

/* A bit for every byte of `a` that is not below the byte of `b`. */
static inline uint32_t epd_at_least4(uint32_t a, uint32_t b) {
  return epd_sum4(epd_pick4(a, b, 0x08040201u, 0u));
}
