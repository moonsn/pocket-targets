import { createSignal, For } from "solid-js";
import { Focusable, Text, View } from "@pocketjs/framework/solid/components";
import { onFrame } from "@pocketjs/framework/solid/lifecycle";
import { BTN } from "@pocketjs/framework/input";

// The panel's 16 grays. A swatch is black and white dots while it changes and
// becomes its gray a second after the last change.
const GRAYS = Array.from({ length: 16 }, (_, level) => {
  const hex = (level * 17).toString(16).padStart(2, "0");
  return `#${hex}${hex}${hex}`;
});

const TRAVEL = 294 - 4 - 28; // the track inside its border, less the knob

function Button(props: { label: string; onPress: () => void }) {
  return (
    <Focusable
      class="flex-1 flex-col items-center py-3 rounded-xl border-2 border-black bg-white active:bg-slate-300"
      onPress={props.onPress}
    >
      <Text class="text-base text-black font-bold">{props.label}</Text>
    </Focusable>
  );
}

export function App() {
  const [count, setCount] = createSignal(0);
  const [moving, setMoving] = createSignal(false);
  const [shown, setShown] = createSignal(true);
  const [knob, setKnob] = createSignal(0);
  const [opacity, setOpacity] = createSignal(1);
  let step = 4;
  let held = 0;

  onFrame((buttons: number) => {
    const pressed = buttons & ~held;
    held = buttons;
    if (pressed & BTN.CROSS) setCount((n) => n + 1);
    if (moving()) {
      const next = knob() + step;
      if (next <= 0 || next >= TRAVEL) step = -step;
      setKnob(Math.max(0, Math.min(TRAVEL, next)));
    }
    const target = shown() ? 1 : 0;
    if (opacity() !== target) {
      const next = opacity() + (target ? 0.04 : -0.04);
      setOpacity(Math.max(0, Math.min(1, next)));
    }
  });

  return (
    <View class="w-full h-full flex-col justify-between p-6 bg-white">
      <View class="flex-col gap-1">
        <Text class="text-2xl text-black font-bold">E-paper</Text>
        <Text class="text-sm text-black">684 × 1216, 16 grays, scanned at 85 Hz</Text>
        <Text class="text-sm text-[#777777]">Gray text is dark ink until it is still.</Text>
      </View>

      <View class="flex-row flex-wrap w-[288]">
        <For each={GRAYS}>
          {(color) => <View style={{ width: 36, height: 40, bgColor: color }} />}
        </For>
      </View>

      <View class="flex-col gap-1 rounded-xl bg-black p-4" style={{ opacity: opacity() }}>
        <Text class="text-lg text-white font-bold">Light ink on black</Text>
        <Text class="text-sm text-[#cccccc]">Fades as dots that switch once each.</Text>
      </View>

      <View class="w-[294] h-[32] rounded-full border-2 border-black bg-white">
        <View class="w-[28] h-[28] rounded-full bg-black" style={{ translateX: knob() + 2, translateY: 2 }} />
      </View>

      <Text class="text-4xl text-black font-bold">{`${count()} taps`}</Text>

      <View class="flex-col gap-3">
        <View class="flex-row gap-3">
          <Button label="Tap" onPress={() => setCount((n) => n + 1)} />
          <Button label="Clear" onPress={() => setCount(0)} />
        </View>
        <View class="flex-row gap-3">
          <Button label="Move" onPress={() => setMoving((on) => !on)} />
          <Button label="Fade" onPress={() => setShown((on) => !on)} />
        </View>
      </View>
    </View>
  );
}
