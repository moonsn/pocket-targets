/* SPDX-License-Identifier: MIT */
/* Lets a moving shape finish its color.
 *
 * Ink is driven for 12 scan frames to black and for 14 to white. A shape that
 * leaves a pixel a little earlier cuts its drive off: the shape is lighter on
 * its way than where it turns around and covers pixels longer.
 *
 * A pixel's home is the rail it showed for the last 0.64 s. A visit is the time
 * it spends on the other one: a shape passes over it. The visit begins at once.
 * If the shape leaves before the drive ends, the visit goes on until the drive
 * is about to end. A drive that is not over turns around without a pre-pulse.
 * Waiting longer would not add color, only length: the shape grows by its way
 * in that time. So a visit is made longer by a frame at most on black, which is
 * dark after half of its drive, and by three on white, which starts late and
 * makes a shape shorter by as much.
 *
 * Only area colors are held: the strokes of text are too narrow to grow. Text
 * has no time of its own either: it is at home when its block has not changed
 * for 0.64 s.
 *
 * Works on the blocks of epd_tone.h: up to 32 rows of 32 pixels, one word each.
 * One thread. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define EPD_HOLD_SIDE 32u

/* Times are in ticks of 4 ms, read once per application frame. Each lies between
 * two frames of 60 Hz, so that a frame that is a little early or late counts the
 * same. */
#define EPD_HOLD_TICK_MS 4u
#define EPD_HOLD_BLACK_TICKS 31u /* 8 frames: a visit to black has its color */
#define EPD_HOLD_WHITE_TICKS 44u /* 11 frames: white, which starts with a pre-pulse */
#define EPD_HOLD_BLACK_LATE 2u   /* the most a visit is made longer: 1 frame */
#define EPD_HOLD_WHITE_LATE 10u  /* 3 frames */
#define EPD_HOLD_VISIT_TICKS 6u  /* 2 frames: a shorter visit ends at once */
#define EPD_HOLD_HOME_TICKS 160u /* a rail kept this long is home */

typedef struct __attribute__((aligned(32))) {
  uint32_t shown[EPD_HOLD_SIDE]; /* the rail each pixel was sent to; 1 is white */
  uint32_t home[EPD_HOLD_SIDE];
  uint32_t solid[EPD_HOLD_SIDE]; /* an area color was part of the visit */
  uint32_t held[EPD_HOLD_SIDE];  /* the shape is gone, the visit goes on */
  uint32_t changed;              /* the last tick a pixel was sent */
  /* Begin of the visit, for pixels that are away from home and solid. */
  uint8_t since[EPD_HOLD_SIDE * EPD_HOLD_SIDE] __attribute__((aligned(32)));
} epd_hold_block;

/* Every pixel is at home on white. */
void epd_hold_init(epd_hold_block *blocks, unsigned count);

/* A block was drawn. `fast` has the rails its pixels are wanted at, `area` the
 * pixels that show an area color. Replaces the bits of held pixels in `fast`.
 * True when the block holds pixels: call epd_hold_release until it has none. */
bool epd_hold_draw(epd_hold_block *block, unsigned rows, uint32_t fast[EPD_HOLD_SIDE],
                   const uint32_t area[EPD_HOLD_SIDE], uint32_t tick);

/* End the waits that are over. `change` gets the pixels to send home and `fast`
 * the rails of the block. True when `change` is not empty; `holding` tells
 * whether pixels still wait. */
bool epd_hold_release(epd_hold_block *block, unsigned rows, uint32_t change[EPD_HOLD_SIDE],
                      uint32_t fast[EPD_HOLD_SIDE], uint32_t tick, bool *holding);

/* Move home the rails that are old enough. Call it at least once in 64 ticks for
 * every block that was drawn, until it returns false: every pixel is at home. */
bool epd_hold_settle(epd_hold_block *block, unsigned rows, uint32_t tick);
