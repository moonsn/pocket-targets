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
| `host/epd_display.{h,c}` | PocketJS display output: strips, convergence, full refresh |
| `host/main.c` | Firmware entry |
| `proj.conf` | SDK and PocketJS options |

## Limits

- Not supported: the three keys on the ADC, frontlight, audio, Wi-Fi, SD card
  and battery readings. Their supplies stay off.
- The SDK's LCD device and EPIC stay off: the panel driver owns LCDC1 and its
  interrupt.
- `CONFIG_EPD_VCOM_MV` is 2100. Set the value on the panel's label with
  `compose({ projConf: ["CONFIG_EPD_VCOM_MV=…"] })`.
