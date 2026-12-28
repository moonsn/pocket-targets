// SiFli SF32LB57 e-paper board (SF32LB57GYD7N6, 16 MB flash, 16 MB PSRAM).
//
// Display: 4.7 inch 684x1216 E0470A03 e-paper on LCDC1's EPD interface, TPS65185
//          power, scanned at 85 Hz while pixels change (`epd_e0470a03`)
// Drawing: PocketJS software rasterizer in Gray8Class (`epd_display.c`)
// Touch:   FT5446 capacitive touch over I2C2
// Button:  KEY1 mapped to `POCKET_BTN_CROSS`
// SDK:     SiFli / RT-Thread SDK (SCons)
import { defineNativeModule } from "../../core/index.ts";
import { createSifliBoardTarget } from "../../kits/sifli/index.ts";
import { SIFLI_SF32LB57_EPD_GYD7N6_BOARD } from "./board.ts";

export {
  SIFLI_SF32LB57_EPD_GYD7N6_BOARD,
  SIFLI_SF32LB57_EPD_GYD7N6_BOARD_SEARCH_PATH,
  SIFLI_SF32LB57_EPD_GYD7N6_PERIPHERALS_DIR,
  SIFLI_SF32LB57_EPD_GYD7N6_PTAB,
  SIFLI_SF32LB57_EPD_GYD7N6_ROOT,
} from "./board.ts";

/** PocketJS display output of the e-paper panel (`epd_display.h`, `sifli_epd_host.h`). */
export const sifliSf32lb57EpdGyd7n6Host = defineNativeModule({
  id: "sifli-sf32lb57-epd-gyd7n6-host",
  root: import.meta.dir,
  description: "E0470A03 e-paper display output: tone mapping, grayscale convergence, full refresh",
  sifli: {
    sources: ["host/epd_display.c", "host/epd_hold.c", "host/epd_page.c", "host/epd_tone.c"],
    includeDirs: ["host"],
    linkerScripts: ["host/psram_code.lds"],
  },
});

const KCONFIG_PROJ = `config CUSTOM_MEM_MAP
    bool
    select custom_mem_map
    default y if !SOC_SIMULATOR

# The touch reader sleeps 1000 / this many ms after each report.
config BSP_TOUCH_SAMPLE_HZ
    int
    default 500

# PocketJS's draw list code takes 55 KB of SRAM.
config POCKETJS_SRAM_CODE
    bool
    default y`;

/** Composable SiFli SF32LB57 e-paper board target (SiFli SDK / SCons). */
export const sifliSf32lb57EpdGyd7n6 = createSifliBoardTarget({
  id: "sifli-sf32lb57-epd-gyd7n6",
  title: "SiFli SF32LB57 e-paper (E0470A03)",
  board: SIFLI_SF32LB57_EPD_GYD7N6_BOARD,
  chip: "SF32LB57",
  memory: "nor",
  root: import.meta.dir,
  host: "pocket.host.json",
  boardSearchPath: "boards",
  hostMain: "host/main.c",
  projConf: ["proj.conf"],
  kconfigProj: KCONFIG_PROJ,
  baseModules: [sifliSf32lb57EpdGyd7n6Host],
  defaultBaud: 1000000,
  nativeTextures: false,
});

export default sifliSf32lb57EpdGyd7n6;
