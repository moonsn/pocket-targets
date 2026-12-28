// Pure path/metadata exports for the SF32LB57 e-paper board package.
// Free of `@pocketjs/framework` imports, so firmware tools without PocketJS
// can resolve the board and driver paths.
import { resolve } from "node:path";

export const SIFLI_SF32LB57_EPD_GYD7N6_BOARD = "sf32lb57-epd-gyd7n6" as const;
export const SIFLI_SF32LB57_EPD_GYD7N6_ROOT = resolve(import.meta.dir);
export const SIFLI_SF32LB57_EPD_GYD7N6_BOARD_SEARCH_PATH = resolve(import.meta.dir, "boards");
export const SIFLI_SF32LB57_EPD_GYD7N6_PERIPHERALS_DIR = resolve(import.meta.dir, "peripherals");
export const SIFLI_SF32LB57_EPD_GYD7N6_PTAB = resolve(
  import.meta.dir,
  "boards",
  SIFLI_SF32LB57_EPD_GYD7N6_BOARD,
  "ptab.json",
);
