# SiFli SF32LB57 e-paper board (E0470A03)

PocketJS target for the SF32LB57GYD7N6 board with the 4.7 inch E0470A03
e-paper panel. The panel is scanned at 85 Hz while pixels change: a change
starts in the next scan frame, also where another change is still running, and
content that has been still for a second settles on its 16-level gray.

| | |
| --- | --- |
| SoC | SF32LB57GYD7N6, Cortex-M33 at 240 MHz, 16 MB flash, 16 MB PSRAM |
| Display | E0470A03, 684×1216 portrait, 16 grays, TPS65185 supply |
| Logical viewport | 342×608 at density 2 |
| Input | FT5446 touch (one contact), KEY1 as `POCKET_BTN_CROSS` |
| Cadence | 60 or 30 Hz |
| Host ID | `sifli-sf32lb57-epd-gyd7n6` |
| Export | `sifliSf32lb57EpdGyd7n6` from `@pocketjs/targets/sifli-sf32lb57-epd-gyd7n6` |

## Build and flash

**The target draws in `Gray8Class`, which `@pocketjs/framework` 0.18.0 does not
have.** Until a release has it, name a PocketJS checkout that does and run its
CLI:

```sh
cd examples/epaper-hello
export POCKETJS_ROOT=/path/to/pocketjs   # has POCKET_PIXEL_FORMAT_GRAY8_CLASS
bun $POCKETJS_ROOT/tools/pocket.ts build
bun $POCKETJS_ROOT/tools/pocket.ts build --deploy -- --port <serial-dev> --with-bootloader
```

`--with-bootloader` is needed once, on a board that ran other firmware. An
older PocketJS stops the build with `This PocketJS has no Gray8Class render
target`.

The SiFli SDK needs the E0470A03 waveform table and the SF32LB57 PTM header:
v2.5.2, `release/v2.5` or `main`. v2.5.0 has neither.

## From PocketJS pixels to the panel

A `Gray8Class` pixel is a luminance and the class of the content that set it.
The class decides what the pixel shows while it changes; the gray is what it
settles on.

| Class | While it changes | When still |
| --- | --- | --- |
| Area color | 8×8 dot pattern; black below 32, white from 224 | its gray |
| Edge of a shape or glyph | black below 128, else white | its gray |
| Text darker than its background | black, or white at the lightest gray | its gray |
| Text lighter than its background | white, or black at the darkest gray | its gray |

1. **A change** goes to black in 12 scan frames (141 ms) or to white in 14
   (164 ms). A pixel that is asked to turn around starts a full drive to the
   new color in the next frame. A fade turns each dot of the pattern once.
2. **Convergence.** A 32×32 block that has not changed for 1 s and is not at
   its gray is driven there in 46 frames (0.54 s). Writing to it cancels that.
3. **Full refresh.** After 12 screens of changed pixels, once the screen has
   been still for 5 s, the vendor's GC16 waveform redraws every pixel in 48
   frames (0.56 s) and clears ghosting. `epd_display_refresh()` asks for one.
4. **Power.** The high-voltage rails go down 3 s after the last frame. The next
   change waits 53 ms for them.

The panel clears itself to white at boot in 41 frames. The waveforms are chosen
for 22 °C: the board's panel thermistor input gives no valid reading.

An application animates at its cadence. When drawing falls behind, up to four
frames in a row run without being drawn, so that time in the application does
not slow down.

### Motion

Ink takes 12 scan frames (141 ms) to black and 14 (164 ms) to white, after a
pre-pulse of 2. A 56-pixel shape at 480 px/s covers a pixel for 117 ms, so its
drive is cut off: the shape is lighter on its way than where it turns around and
covers pixels longer. `epd_hold` lets the drive finish:

- **A pixel changes at once when a shape reaches it. When the shape leaves
  before the drive ends, the pixel goes back once the drive is about to end:** at
  most one frame later from black and three from white, at 60 Hz.
- The driver finds the shapes itself. A pixel's home is the color it showed for
  the last 0.64 s; a shorter time on the other color is a visit. A change that
  stays is never late.
- Only the area class is held, and only visits of about 32 ms or more. Text and
  thin lines are too narrow to grow.

A longer wait makes the shape longer and hardly darker: ink is 97% black after
117 ms. From the drive codes and an ink curve fitted to a photo of the panel
(`tests/sifli-epd-hold.c`), for a disc of 56 pixels:

| Disc | Length without, with | Color on its way without, with | At the turn without, with |
| --- | --- | --- | --- |
| black, 480 px/s | 69, 77 | 0.91, 0.95 | 0.97, 0.99 |
| black, 240 px/s | 67, 67 | 0.98, 0.98 | 0.99, 1.00 |
| white, 480 px/s | 33, 57 | 0.55, 0.82 | 0.77, 0.97 |

A fast shape stays a little darker at the turn. Moving more slowly than its size
per 141 ms removes the difference.

### What a frame can change

Measured with a film and a list of text at 240 MHz: a frame takes 3 to 5 ms when
nothing changes, and about 0.2 ms for each 32×32 block of text that is drawn.
60 Hz leaves room for about 60 blocks. The runtime covers a frame's changes with at
most 8 rectangles, and two that touch become one. So the cost of a frame is
that of the rectangles around its changes:

- Let shapes start and end on multiples of 16 logical pixels.
- Keep a gap between things that change in the same frame. A ring costs as much
  as the square around it; two bars cost two bars.
- Create nodes at the start and show them with their opacity. Creating 627
  nodes stopped the frames for 2 s, with the engines still running from flash.
- White blocks that were white before cost little: they are not converted again.
- Content that only moves is not drawn again. A list with 5 rows of two short
  lines is redrawn every 50 to 58 ms on average while a finger drags it, 17 to 20
  times a second; the longest time between two redraws in a drag was 60 to
  170 ms. Drawing all of it took 110 to 140 ms. JavaScript takes about 11 ms of
  each redraw.

### Content that moves

The runtime compares two draw lists. When a part of the screen has only moved,
it calls `move_pixels` and draws what the move uncovers. `epd_page` keeps what
the application drew, two bits per pixel in 208 KB of PSRAM: moving it is a
shift of words, and the panel gets the pixels that differ.

- An area with a gray from 33 to 221 has a dot pattern that is tied to the
  screen. A part that contains one is drawn again, unless it moves by a multiple
  of 8 pixels in both directions.
- Grays are not in the page. Pixels that moved go to black or white, and the
  block converges when it is still, as after any change.
- **A sliding position is rounded to whole logical pixels**, 2 pixels of the
  panel, so that the two frames differ by a move.

### Memory

| Part | Where | Size |
| --- | --- | --- |
| Code of QuickJS and of the PocketJS engine | PSRAM, copied from flash at start (`host/psram_code.lds`) | 2.3 MB |
| Application package, when it has 4 MB or less | PSRAM, copied from flash at start | 4 MB reserved |
| Panel state, page and the home colors of `epd_hold` | PSRAM | 2.4 MB |

PSRAM fills a cache line in about 50 cycles and flash in about 190. With the
code in flash, a drag of the list took 82 ms per redraw instead of 70.

## Native modules

A module that lists `sifliSf32lb57EpdGyd7n6Host` in `depends` can include
`sifli_epd_host.h` (runtime, guest, extra input sources) and `epd_display.h`
(`epd_display_refresh`, `epd_display_stats_get`).

## Files

| Path | Content |
| --- | --- |
| `peripherals/epd_e0470a03/` | Panel driver without PocketJS: [README](./peripherals/epd_e0470a03/README.md) |
| `peripherals/ft5446/` | FT5446 driver for the SDK's touch device |
| `boards/sf32lb57-epd-gyd7n6/` | SDK board package: pins, power, clocks, partitions |
| `host/epd_tone.{h,c}` | `Gray8Class` to black/white and 16 grays |
| `host/epd_hold.{h,c}` | Lets the ink settle behind moving shapes |
| `host/epd_page.{h,c}` | What the application drew, for content that moves |
| `host/epd_bytes.h` | Four pixels at a time with the Cortex-M33 DSP instructions |
| `host/epd_display.{h,c}` | PocketJS display output: strips, moves, convergence, full refresh |
| `host/main.c` | Firmware entry |
| `host/psram_code.lds` | Linker script fragment: the engines run from PSRAM |
| `proj.conf` | SDK and PocketJS options |

## Limits

- Not supported: the three keys on the ADC, frontlight, audio, Wi-Fi, SD card
  and battery readings. Their supplies stay off.
- A pixel that blinks faster than 0.64 s has no settled home color, and
  `epd_hold` treats it by the last one it had. Where text stood before, its
  strokes may stay up to three frames longer than the pixels around them. Keep
  a blinking area on for 12 frames or more.
- The SDK's LCD device and EPIC stay off: the panel driver owns LCDC1 and its
  interrupt.
- `CONFIG_EPD_VCOM_MV` is 2100. Set the value on the panel's label with
  `compose({ projConf: ["CONFIG_EPD_VCOM_MV=…"] })`.
