/* SPDX-License-Identifier: MIT */
/* One track through the board's speaker, started at a given time. */
#ifndef EPD_SPEAKER_H
#define EPD_SPEAKER_H

#include <stdbool.h>
#include <stdint.h>

struct JSContext;

/* Mono IMA ADPCM without blocks or headers: 4 bits a sample, low nibble first,
 * from predictor 0 and step index 0. */
typedef struct {
  const uint8_t *data; /* stays valid */
  uint32_t bytes;
  uint32_t rate; /* 8000, 16000, 24000, 32000 or 48000 */
} epd_speaker_track;

/* The track JavaScript plays. */
void epd_speaker_set_track(const epd_speaker_track *track);

/* Play from the start so that the first sample is heard at `at_ms`, a time of
 * rt_tick_get() in milliseconds; from the middle when that has passed. The
 * amplifier needs about 0.3 s before. Volume is 0 to 15. Stops what plays. */
bool epd_speaker_play(uint32_t at_ms, uint8_t volume);
void epd_speaker_stop(void);

/* While the track plays: what is heard now, and how much later than asked. */
bool epd_speaker_position(int32_t *at_ms, int32_t *late_ms);

/* Hook: globalThis.epaperSpeaker = {play(at, volume), stop()}. */
void epd_speaker_guest_ready(void *context, struct JSContext *js);

#endif
