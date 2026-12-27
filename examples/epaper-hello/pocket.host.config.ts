import { defineHostConfig } from "@pocketjs/framework/host-config";
import { sifliSf32lb57EpdGyd7n6 } from "../../targets/sifli-sf32lb57-epd-gyd7n6/index.ts";

export default defineHostConfig({
  host: sifliSf32lb57EpdGyd7n6,
  app: {
    id: "dev.pocketjs.epaper.hello",
    title: "E-paper Hello",
    version: "0.1.0",
    entry: "main.tsx",
    output: "epaper-hello",
    framework: "solid",
    viewport: { fixed: { logical: [342, 608], presentation: "native" } },
    features: ["input.touch", "input.buttons", "text.glyphs.baked"],
    tickHz: 60,
  },
});
