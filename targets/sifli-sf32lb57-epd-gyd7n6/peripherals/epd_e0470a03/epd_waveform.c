/* SPDX-License-Identifier: MIT */
#include "epd_waveform.h"

#include <rtthread.h>
#include <stddef.h>
#include <string.h>

#include "epd_waveform_bin_reader.h"

/* The SDK's file; ../SConscript puts its directory on the assembler's path. */
__asm__("    .pushsection .rodata.epd_waveform_table, \"a\"\n"
        "    .balign 4\n"
        "epd_waveform_table:\n"
        "    .incbin \"epd_waveform.bin\"\n"
        "epd_waveform_table_end:\n"
        "    .popsection\n");
extern const uint8_t epd_waveform_table[], epd_waveform_table_end[];

/* Called by the SDK's libepd_waveform_bin_reader_gcc.a. */
void *waveform_bin_reader_malloc(size_t size) { return rt_malloc(size); }
void waveform_bin_reader_free(void *memory) { rt_free(memory); }
int waveform_bin_reader_read_data(uint32_t offset, uint8_t *buffer, uint32_t size) {
  const uint32_t length = (uint32_t)(epd_waveform_table_end - epd_waveform_table);
  if (offset > length || size > length - offset)
    return 0;
  memcpy(buffer, epd_waveform_table + offset, size);
  return (int)size;
}

/* The library writes codes into bits 3 and 4 of each entry. */
static uint32_t entries[256];

static inline uint8_t code(unsigned index) { return (uint8_t)(entries[index] >> 3 & 3u); }

bool epd_waveform_init(void) {
  return waveform_bin_reader_init((uint32_t)(epd_waveform_table_end - epd_waveform_table)) == EPD_WAVEFORM_ERR_OK;
}

uint32_t epd_waveform_select(epd_waveform_mode mode, int celsius) {
  return waveform_bin_reader_get_frames(celsius, (WAVE_TABLE_MODE_T)mode);
}

void epd_waveform_frame(uint32_t frame, uint8_t packed[EPD_WAVEFORM_FRAME_BYTES]) {
  waveform_bin_reader_fill_lut(entries, frame);
  memset(packed, 0, EPD_WAVEFORM_FRAME_BYTES);
  for (unsigned i = 0; i < 256u; ++i)
    packed[i / 4u] |= (uint8_t)(code(i) << (2u * (i % 4u)));
}

uint32_t epd_waveform_converge(uint32_t frames, uint8_t (*drive)[EPD_CONVERGE_CODES]) {
  uint32_t used = 0;
  for (uint32_t frame = 0; frame < frames; ++frame) {
    waveform_bin_reader_fill_lut(entries, frame);
    for (unsigned gray = 1; gray <= EPD_CONVERGE_LEVELS; ++gray) {
      const uint8_t from_black = code(gray), from_white = code(0xf0u | gray);
      drive[frame][gray - 1u] = from_black;
      drive[frame][EPD_CONVERGE_LEVELS + gray - 1u] = from_white;
      if (from_black != EPD_CODE_HOLD || from_white != EPD_CODE_HOLD)
        used = frame + 1u;
    }
  }
  return used;
}
