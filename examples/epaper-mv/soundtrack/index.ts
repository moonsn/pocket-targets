// The film's music for the board's speaker: soundtrack.adpcm, 24 kHz mono.
import { defineNativeModule } from "../../../core/index.ts";
import { sifliSf32lb57EpdGyd7n6Speaker } from "../../../targets/sifli-sf32lb57-epd-gyd7n6/index.ts";

export const soundtrack = defineNativeModule({
  id: "epaper-mv-soundtrack",
  root: import.meta.dir,
  depends: [sifliSf32lb57EpdGyd7n6Speaker],
  sifli: { sources: ["soundtrack.c"], includeDirs: ["."], ccflags: [`-Wa,-I${import.meta.dir}`] },
  hooks: { headers: ["soundtrack.h"], init: "soundtrack_init" },
});
