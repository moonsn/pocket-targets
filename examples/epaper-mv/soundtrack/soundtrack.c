/* SPDX-License-Identifier: MIT */
#include "soundtrack.h"

#include "epd_speaker.h"

/* soundtrack.adpcm is in this directory, which the assembler searches. */
__asm__(".section .rodata.soundtrack, \"a\"\n"
        ".global soundtrack_data\n"
        "soundtrack_data:\n"
        ".incbin \"soundtrack.adpcm\"\n"
        ".global soundtrack_end\n"
        "soundtrack_end:\n"
        ".previous\n");
extern const uint8_t soundtrack_data[], soundtrack_end[];

void soundtrack_init(void) {
  const epd_speaker_track track = {
      .data = soundtrack_data, .bytes = (uint32_t)(soundtrack_end - soundtrack_data), .rate = 24000};
  epd_speaker_set_track(&track);
}
