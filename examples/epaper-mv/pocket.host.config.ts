import { defineHostConfig } from "@pocketjs/framework/host-config";
import {
  sifliSf32lb57EpdGyd7n6,
  sifliSf32lb57EpdGyd7n6Controls,
} from "../../targets/sifli-sf32lb57-epd-gyd7n6/index.ts";
import { soundtrack } from "./soundtrack/index.ts";

export default defineHostConfig({
  host: sifliSf32lb57EpdGyd7n6.compose({ modules: [sifliSf32lb57EpdGyd7n6Controls, soundtrack] }),
  app: {
    id: "dev.pocketjs.epaper.mv",
    title: "How e-paper moves",
    version: "0.1.0",
    entry: "main.tsx",
    output: "epaper-mv",
    framework: "solid",
    viewport: { fixed: { logical: [342, 608], presentation: "native" } },
    features: ["input.buttons", "input.touch", "text.glyphs.baked"],
    tickHz: 60,
    fonts: {
      faces: {
        title: "fonts/title.ttf", label: "fonts/label.ttf", note: "fonts/note.ttf",
        digits: "fonts/digits.ttf", brand: "fonts/brand.ttf",
      },
      slots: [
        { slot: 24, px: 28, face: "title", lineHeight: 40 },
        { slot: 25, px: 20, face: "label", lineHeight: 28 },
        { slot: 26, px: 16, face: "note", lineHeight: 24 },
        { slot: 27, px: 60, face: "digits", lineHeight: 72 },
        { slot: 28, px: 60, face: "brand", lineHeight: 72 },
        { slot: 29, px: 16, face: "brand", lineHeight: 24 },
      ],
    },
  },
});
