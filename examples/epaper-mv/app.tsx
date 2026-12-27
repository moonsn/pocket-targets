// A film about the panel driver of the SF32LB57 e-paper board: why e-paper is
// slow, and what lets it move.
//
// The board draws about 30 blocks of 32x32 pixels in a sixtieth of a second, and
// what changes in a frame is covered by at most 8 rectangles; two that touch
// become one. So little changes in one frame, and large things come in parts.
// Creating a node takes over a millisecond: all of them exist from the start and
// show by their opacity.
import { createSignal } from "solid-js";
import { jump } from "@pocketjs/framework/animation";
import { BTN } from "@pocketjs/framework/input";
import type { NodeMirror } from "@pocketjs/framework/solid";
import { Image, Text, View } from "@pocketjs/framework/solid/components";
import { onFrame } from "@pocketjs/framework/solid/lifecycle";
import { milliseconds, refreshPanel, setFrontlight } from "../../targets/sifli-sf32lb57-epd-gyd7n6/controls.ts";
import { playTrack } from "../../targets/sifli-sf32lb57-epd-gyd7n6/speaker.ts";
import { BLACK, GRAINS } from "./grains.ts";
import { hide, hideAll, Item, keep, show } from "./item.tsx";
import { FactList, type List } from "./list.tsx";
import {
  ASKED, BAR, FIRST_PUSH, LENGTH, PUSH, REDRAWS, REFRESH, SHOTS, SLOW_PUSH, TURNED, type Shot,
} from "./score.ts";

const W = 342;
const H = 608;
/** White before the first bar, for `WHITE` and the full refresh. */
const LEAD = 90;
/** Frames in which the screen turns white, before a full refresh clears it. */
const WHITE = 40;
/** Pushes until a pixel is black, and until it is white. */
const TO_BLACK = 12;
const TO_WHITE = 14;

// ---- The timeline ------------------------------------------------------------------

const cues = new Map<number, (() => void)[]>();
const spans: { from: number; to: number; run: (t: number) => void }[] = [];

/** Runs once, in frame `t` of a shot. */
function at(shot: Shot, t: number, run: () => void): void {
  const frame = SHOTS[shot] * BAR + t;
  const others = cues.get(frame);
  if (others === undefined) cues.set(frame, [run]);
  else others.push(run);
}

/** Runs in each frame of a shot from `from` until before `to`. */
function during(shot: Shot, from: number, to: number, run: (t: number) => void): void {
  const start = SHOTS[shot] * BAR;
  spans.push({ from: start + from, to: start + to, run });
}

/** For cues that need the nodes: runs when all of them exist. */
const built: (() => void)[] = [];

function play(now: number): void {
  for (const run of cues.get(now) ?? []) run();
  for (const span of spans) if (now >= span.from && now < span.to) span.run(now - span.from);
}

// ---- Parts of a shot --------------------------------------------------------------

type Nodes = readonly NodeMirror[] | (() => readonly NodeMirror[]);

/** Shows or hides one after another, `every` frames apart. */
function inTurn(shot: Shot, t: number, every: number, nodes: Nodes, how = show): void {
  built.push(() => {
    const list = typeof nodes === "function" ? nodes() : nodes;
    list.forEach((node, i) => at(shot, t + i * every, () => how(node)));
  });
}

function Label(props: { x: number; y: number; text: string; small?: boolean; white?: boolean; ref: (node: NodeMirror) => void }) {
  return (
    <Item x={props.x} y={props.y} ref={props.ref}>
      {props.small === true
        ? <Text class={props.white === true ? "text-[16px] font-note text-white" : "text-[16px] font-note text-black"}>{props.text}</Text>
        : <Text class={props.white === true ? "text-[20px] font-label text-white" : "text-[20px] font-label text-black"}>{props.text}</Text>}
    </Item>
  );
}

/** Ends at the right margin. */
function Result(props: { y: number; text: string; ref: (node: NodeMirror) => void }) {
  return (
    <Item x={178} y={props.y} w={140} h={28} ref={props.ref}>
      <View class="w-full flex-row justify-end">
        <Text class="text-[20px] font-label text-black">{props.text}</Text>
      </View>
    </Item>
  );
}

/** The two lines at the top that say what the shot is about. */
function Caption(props: { lines: readonly [string, string]; from: Shot; to: readonly [Shot, number] }) {
  const lines: NodeMirror[] = [];
  const caption = props.lines.map((text, i) => (
    <Item x={24} y={24 + i * 40} ref={keep(lines)}>
      <Text class="text-[28px] font-title text-black">{text}</Text>
    </Item>
  ));
  inTurn(props.from, 10, 6, lines);
  inTurn(props.to[0], props.to[1], 1, lines, hide);
  return <>{caption}</>;
}

// ---- 1. The old way ------------------------------------------------------------------

const STOPS = [61, 134, 207, 280];
const BALL = 64;

function Problem() {
  let ball!: NodeMirror;
  let spot!: NodeMirror;
  const ground: NodeMirror[] = [];
  const notes: NodeMirror[] = [];
  at("problem", 0, () => jump(ball, "translateX", 0));
  inTurn("problem", 22, 2, ground);
  at("problem", 30, () => show(ball));
  inTurn("problem", 40, 1, notes);
  REDRAWS.forEach((t, i) => {
    at("problem", t, refreshPanel);
    // The panel takes no changes during a full refresh: the step shows after it.
    at("problem", t + 2, () => jump(ball, "translateX", STOPS[i + 1] - STOPS[0]));
  });
  at("problem", 420, () => show(spot));
  inTurn("problem", 440, 1, () => [...notes, ...ground], hide);
  at("why", 6, () => hide(ball, spot));
  return (
    <>
      <Caption lines={["墨水屏换一次画面，", "要等半秒"]} from="problem" to={["problem", 450]} />
      <Item x={24} y={376} w={294} h={2} color="#000000" ref={keep(ground)} />
      {STOPS.map((x) => <Item x={x - 1} y={378} w={2} h={8} color="#000000" ref={keep(ground)} />)}
      <Item x={STOPS[0] - BALL / 2} y={312} w={BALL} h={BALL} radius={BALL / 2} color="#000000" ref={(node) => { ball = node; }} />
      <Item x={STOPS[3] - 6} y={338} w={12} h={12} line={2} lineColor="#ffffff" ref={(node) => { spot = node; }} />
      <Label x={24} y={560} text="老办法：整屏刷新，一次 0.56 秒" small ref={keep(notes)} />
    </>
  );
}

// ---- 2. One pixel --------------------------------------------------------------------

const CELL = { x: 75, y: 216, size: 192 };

function Why() {
  const zoom: NodeMirror[] = [];
  const parts: NodeMirror[] = [];
  const pushes: NodeMirror[] = [];
  const grains: NodeMirror[] = [];
  let cell!: NodeMirror;
  let seen!: NodeMirror;
  const [count, setCount] = createSignal("0");
  const place = (push: number) => {
    const to = GRAINS[push];
    const from = GRAINS[0];
    grains.forEach((node, i) => {
      jump(node, "translateX", to[2 * i] - from[2 * i]);
      jump(node, "translateY", to[2 * i + 1] - from[2 * i + 1]);
    });
  };
  // From a spot on the ball to the box: each frame of the zoom is a square.
  at("why", 0, () => { place(0); setCount("0"); jump(seen, "opacity", 0); show(zoom[0]); });
  for (let i = 0; i < 3; ++i) at("why", 5 * (i + 1), () => { hide(zoom[i]); show(zoom[i + 1] ?? cell); });
  inTurn("why", 40, 4, parts);
  for (let push = 1; push <= TO_BLACK; ++push)
    at("why", FIRST_PUSH.why + (push - 1) * SLOW_PUSH, () => {
      place(push);
      show(pushes[push - 1]);
      setCount(String(push));
      jump(seen, "opacity", push / TO_BLACK);
    });
  inTurn("why", 576, 2, () => [...parts, cell], hide);
  inTurn("why", 580, 1, pushes, hide);
  const square = (i: number) => {
    const part = i / 4;
    const size = Math.round(12 + (CELL.size - 12) * part);
    const x = STOPS[3] + (CELL.x + CELL.size / 2 - STOPS[3]) * part;
    const y = 344 + (CELL.y + CELL.size / 2 - 344) * part;
    return <Item x={Math.round(x - size / 2)} y={Math.round(y - size / 2)} w={size} h={size} line={2} ref={keep(zoom)} />;
  };
  return (
    <>
      <Caption lines={["墨粒要推 12 次，", "才会变黑"]} from="why" to={["why", 574]} />
      {[1, 2, 3].map(square)}
      <Item x={CELL.x} y={CELL.y} w={CELL.size} h={CELL.size} radius={16} line={3} ref={(node) => { cell = node; }}>
        {Array.from({ length: GRAINS[0].length / 2 }, (_, i) => (
          <View
            class="absolute w-[18] h-[18]"
            ref={keep(grains)}
            style={{ insetL: GRAINS[0][2 * i], insetT: GRAINS[0][2 * i + 1], radius: 9, bgColor: "#000000" }}
          >
            {i < BLACK ? null : <View class="absolute left-[2] top-[2] w-[14] h-[14] rounded-full bg-white" />}
          </View>
        ))}
      </Item>
      <Label x={CELL.x} y={132} text="从上面看" small ref={keep(parts)} />
      <Item x={CELL.x} y={160} w={CELL.size} h={32} line={2} ref={keep(parts)}>
        <View ref={(node: NodeMirror) => { seen = node; }} class="absolute left-0 top-0 w-full h-full bg-black" style={{ opacity: 0 }} />
      </Item>
      <Item x={CELL.x} y={424} w={CELL.size} h={24} ref={keep(parts)}>
        {Array.from({ length: TO_BLACK }, (_, i) => (
          <View class="absolute top-0 w-[14] h-[24]" style={{ insetL: i * 16 + 1, borderWidth: 1, borderColor: "#000000" }} />
        ))}
      </Item>
      {Array.from({ length: TO_BLACK }, (_, i) => (
        <Item x={CELL.x + i * 16 + 1} y={424} w={14} h={24} color="#000000" ref={keep(pushes)} />
      ))}
      <Item x={CELL.x} y={464} w={80} h={72} ref={keep(parts)}>
        <Text class="text-[60px] font-digits text-black">{count()}</Text>
      </Item>
      <Label x={CELL.x + 84} y={496} text="/ 12 次" ref={keep(parts)} />
      <Label x={24} y={560} text="一颗像素的剖面示意，慢放 40 倍" small ref={keep(parts)} />
    </>
  );
}

// ---- 3 and 4. One count for all, and one for each --------------------------------------

const TIME = 72;
const TICK = 10;
const ROW = 36;

/** Four pixels that are asked to turn black one after another. `begins` gives the
 * push at which one starts. */
function Lanes(props: {
  y: number; shot: "shared" | "own"; name: string; result: string; pushes: number;
  begins: (asked: number) => number; all: NodeMirror[];
}) {
  const { shot, y, begins, pushes } = props;
  const first = FIRST_PUSH[shot];
  const still: NodeMirror[] = [];
  const marks: NodeMirror[] = [];
  const cells: NodeMirror[] = [];
  const inks: NodeMirror[] = [];
  let head!: NodeMirror;
  let result!: NodeMirror;
  const boxes: { row: number; push: number; waits: boolean }[] = [];
  ASKED.forEach((asked, row) => {
    for (let push = asked; push < begins(asked) + TO_BLACK; ++push) boxes.push({ row, push, waits: push < begins(asked) });
  });
  at(shot, 0, () => { inks.forEach((node) => jump(node, "opacity", 0)); jump(head, "translateX", 0); });
  inTurn(shot, 26, 3, still);
  at(shot, first - 20, () => show(head));
  for (let push = 0; push < pushes; ++push)
    at(shot, first + push * PUSH, () => {
      jump(head, "translateX", (push + 1) * TICK);
      ASKED.forEach((asked, row) => {
        if (asked === push) show(marks[row]);
        const done = push + 1 - begins(asked);
        if (done > 0 && done <= TO_BLACK) jump(inks[row], "opacity", done / TO_BLACK);
      });
      boxes.forEach((box, i) => { if (box.push === push) show(cells[i]); });
    });
  at(shot, first + pushes * PUSH, () => hide(head));
  at(shot, first + pushes * PUSH + 12, () => show(result));
  built.push(() => props.all.push(result, ...still, ...marks, ...cells));
  const top = (row: number) => y + 40 + row * ROW;
  return (
    <>
      <Label x={24} y={y} text={props.name} ref={keep(still)} />
      <Result y={y} text={props.result} ref={(node) => { result = node; }} />
      {ASKED.map((asked, row) => (
        <>
          <Item x={24} y={top(row)} w={28} h={24} line={2} ref={keep(still)}>
            <View ref={keep(inks)} class="absolute left-0 top-0 w-full h-full bg-black" style={{ opacity: 0 }} />
          </Item>
          <Item x={TIME} y={top(row) + 23} w={240} h={1} color="#000000" ref={keep(still)} />
          <Item x={TIME + asked * TICK - 1} y={top(row) - 9} w={10} h={8} ref={keep(marks)}>
            <Image class="absolute left-0 top-0 w-[16] h-[8]" src="assets/mark.png" />
          </Item>
        </>
      ))}
      {boxes.map(({ row, push, waits }) => waits
        ? <Item x={TIME + push * TICK} y={top(row)} w={8} h={24} line={1} ref={keep(cells)} />
        : <Item x={TIME + push * TICK} y={top(row)} w={8} h={24} color="#000000" ref={keep(cells)} />)}
      <Item x={TIME - 1} y={y + 32} w={2} h={144} color="#000000" ref={(node) => { head = node; }} />
    </>
  );
}

function Counts() {
  const legend: NodeMirror[] = [];
  const rounds: NodeMirror[] = [];
  const all: NodeMirror[] = [];
  const view = (
    <>
      <Caption lines={["全屏共用一个计数，", "后来的都得等"]} from="shared" to={["shared", 594]} />
      <Caption lines={["每个像素自己计数，", "随到随走"]} from="own" to={["own", 462]} />
      <Lanes y={128} shot="shared" name="老办法" result="最久等 9 次" pushes={24} begins={(asked) => (asked === 0 ? 0 : TO_BLACK)} all={all} />
      <Lanes y={344} shot="own" name="新办法" result="不用等" pushes={21} begins={(asked) => asked} all={all} />
      <Label x={TIME + 36} y={304} text="第一轮" small ref={keep(rounds)} />
      <Item x={TIME + 12 * TICK - 1} y={304} w={1} h={20} color="#000000" ref={keep(rounds)} />
      <Label x={TIME + 156} y={304} text="第二轮" small ref={keep(rounds)} />
      <Item x={24} y={568} w={10} h={8} ref={keep(legend)}><Image class="absolute left-0 top-0 w-[16] h-[8]" src="assets/mark.png" /></Item>
      <Label x={38} y={560} text="要变黑" small ref={keep(legend)} />
      <Item x={102} y={562} w={8} h={20} line={1} ref={keep(legend)} />
      <Label x={114} y={560} text="在等" small ref={keep(legend)} />
      <Item x={162} y={562} w={8} h={20} color="#000000" ref={keep(legend)} />
      <Label x={174} y={560} text="在推" small ref={keep(legend)} />
      <Label x={238} y={560} text="慢放 20 倍" small ref={keep(legend)} />
    </>
  );
  inTurn("shared", 70, 2, legend);
  at("shared", FIRST_PUSH.shared, () => show(rounds[0]));
  at("shared", FIRST_PUSH.shared + TO_BLACK * PUSH, () => show(rounds[1], rounds[2]));
  built.push(() => all.push(...rounds, ...legend));
  leave("own", 460, all);
  return view;
}

// ---- 5. Turning around -----------------------------------------------------------------

/** How black the pixel is after a push, 0 to 1. */
function blackness(push: number, turned: number): number {
  return push < turned ? (push + 1) / TO_BLACK : Math.max(0, turned / TO_BLACK - (push + 1 - turned) / TO_WHITE);
}

function Turn() {
  const all: NodeMirror[] = [];
  const notes: NodeMirror[] = [];
  const TICKS = TO_BLACK + TO_WHITE;
  const chart = (y: number, turned: number, name: string, result: string) => {
    const still: NodeMirror[] = [];
    const bars: NodeMirror[] = [];
    const mark: NodeMirror[] = [];
    let ink!: NodeMirror;
    let verdict!: NodeMirror;
    const base = y + 152;
    const ends = turned + Math.ceil((turned / TO_BLACK) * TO_WHITE);
    const view = (
      <>
        <Label x={24} y={y} text={name} ref={keep(still)} />
        <Item x={24} y={base - 32} w={32} h={32} line={2} ref={keep(still)}>
          <View ref={(node: NodeMirror) => { ink = node; }} class="absolute left-0 top-0 w-full h-full bg-black" style={{ opacity: 0 }} />
        </Item>
        <Item x={TIME} y={base} w={TICKS * 9} h={2} color="#000000" ref={keep(still)} />
        <Item x={TIME + TURNED * 9 - 1} y={y + 37} w={10} h={8} ref={keep(mark)}><Image class="absolute left-0 top-0 w-[16] h-[8]" src="assets/mark.png" /></Item>
        <Label x={TIME + TURNED * 9 + 12} y={y + 29} text="改成要白" small ref={keep(mark)} />
        <Result y={y + 60} text={result} ref={(node) => { verdict = node; }} />
        {Array.from({ length: TICKS }, (_, push) => {
          const height = Math.max(1, Math.round(96 * blackness(push, turned)));
          return push >= TURNED && push < turned
            ? <Item x={TIME + push * 9} y={base - height} w={8} h={height} line={1} ref={keep(bars)} />
            : <Item x={TIME + push * 9} y={base - height} w={8} h={height} color="#000000" ref={keep(bars)} />;
        })}
      </>
    );
    at("turn", 0, () => jump(ink, "opacity", 0));
    inTurn("turn", 26, 3, still);
    for (let push = 0; push < TICKS; ++push)
      at("turn", FIRST_PUSH.turn + push * PUSH, () => {
        const black = blackness(push, turned);
        if (push === TURNED) show(...mark);
        if (black > 0) show(bars[push]);
        if (push < ends) jump(ink, "opacity", black);
      });
    at("turn", FIRST_PUSH.turn + ends * PUSH, () => show(verdict));
    built.push(() => all.push(...still, ...mark, verdict, ...bars));
    return view;
  };
  const view = (
    <>
      <Caption lines={["走到一半，", "也能回头"]} from="turn" to={["turn", 570]} />
      {chart(128, TO_BLACK, "老办法：先走完，再回头", "多走 6 步")}
      {chart(336, TURNED, "新办法：当场回头", "不多走")}
      <Label x={24} y={560} text="柱子越高，像素越黑" small ref={keep(notes)} />
      <Label x={238} y={560} text="慢放 20 倍" small ref={keep(notes)} />
    </>
  );
  inTurn("turn", 60, 2, notes);
  built.push(() => all.push(...notes));
  leave("turn", 572, all);
  return view;
}

/** Hides everything in 20 frames. */
function leave(shot: Shot, t: number, nodes: readonly NodeMirror[]): void {
  built.push(() => {
    const each = Math.ceil(nodes.length / 20);
    for (let i = 0; i < nodes.length; i += each) at(shot, t + i / each, () => hide(...nodes.slice(i, i + each)));
  });
}

// ---- 6. Dots, then grays ----------------------------------------------------------------

const LAKE = [
  "assets/lake-00.png", "assets/lake-01.png", "assets/lake-02.png", "assets/lake-03.png",
  "assets/lake-04.png", "assets/lake-05.png", "assets/lake-06.png", "assets/lake-07.png",
  "assets/lake-08.png", "assets/lake-09.png", "assets/lake-10.png", "assets/lake-11.png",
];
/** One for each place of the moon in the driver's 8 rows of dots. */
const LOUPE = ["assets/loupe-0.png", "assets/loupe-1.png", "assets/loupe-2.png", "assets/loupe-3.png", "assets/loupe-gray.png"];
/** The top of the moon, before and after it has risen. */
const MOON = { x: 112, from: 352, to: 168 };
/** After the lake has settled on its grays: the driver repaints it for that. */
const RISE = { from: 150, to: 360 };

function Gray() {
  const lake: NodeMirror[] = [];
  const loupe: NodeMirror[] = [];
  const bar: NodeMirror[] = [];
  const words: NodeMirror[] = [];
  let ridge!: NodeMirror;
  let moon!: NodeMirror;
  let frame!: NodeMirror;
  let loupeWords!: NodeMirror;
  at("gray", 0, () => jump(moon, "translateY", 0));
  inTurn("gray", 26, 2, lake);
  at("gray", 52, () => show(ridge));
  at("gray", 60, () => show(words[0]));
  at("gray", RISE.from - 4, () => show(moon));
  at("gray", RISE.from + 96, () => show(frame, loupeWords));
  let shown = 0;
  during("gray", RISE.from, RISE.to + 1, (t) => {
    if (t % 2 !== 0) return;
    const along = t / (RISE.to - RISE.from);
    const y = MOON.from + Math.round((MOON.to - MOON.from) * (1 - (1 - along) ** 1.6));
    jump(moon, "translateY", y - MOON.from);
    if (t < 96 || (t % 12 !== 0 && t !== RISE.to - RISE.from)) return;
    const next = y % 4;
    show(loupe[next]);
    if (next !== shown) hide(loupe[shown]);
    shown = next;
  });
  at("gray", RISE.to + 4, () => { hide(words[0]); show(words[1], bar[0]); });
  // The driver waits until a block has been still for a second.
  for (let i = 1; i <= 10; ++i) at("gray", RISE.to + 6 * i, () => show(bar[i]));
  at("gray", RISE.to + 62, () => { hide(words[1], ...bar); show(words[2]); });
  at("gray", RISE.to + 72, () => { show(loupe[4]); hide(...loupe.slice(0, 4)); });
  at("gray", 572, () => hide(moon, frame, loupeWords, ...loupe, words[2]));
  at("gray", 574, () => hide(ridge));
  inTurn("gray", 575, 2, lake, hide);
  return (
    <>
      <Caption lines={["动的时候用黑白，", "停下来补灰阶"]} from="gray" to={["gray", 570]} />
      {LAKE.map((src, i) => (
        <Item x={(i % 3) * 128} y={128 + Math.floor(i / 3) * 128} w={128} h={128} ref={keep(lake)}>
          <Image class="absolute left-0 top-0 w-[128] h-[128]" src={src} />
        </Item>
      ))}
      <Item x={MOON.x} y={MOON.from} w={112} h={112} ref={(node) => { moon = node; }}>
        <Image class="absolute left-0 top-0 w-[128] h-[128]" src="assets/moon.png" />
        <View class="absolute left-[58] top-[23] w-[26] h-[26]" style={{ borderWidth: 1.5, borderColor: "#000000" }} />
      </Item>
      <Item x={112} y={304} w={128} h={192} ref={(node) => { ridge = node; }}>
        <Image class="absolute left-0 top-0 w-[128] h-[128]" src="assets/ridge-0.png" />
        <Image class="absolute left-0 top-[128] w-[128] h-[64]" src="assets/ridge-1.png" />
      </Item>
      <Item x={14} y={446} w={100} h={100} color="#ffffff" ref={(node) => { frame = node; }} />
      {LOUPE.map((src) => (
        <Item x={16} y={448} w={96} h={96} ref={keep(loupe)}><Image class="absolute left-0 top-0 w-[128] h-[128]" src={src} /></Item>
      ))}
      <Label x={122} y={524} text="放大 4 倍" small white ref={(node) => { loupeWords = node; }} />
      <Label x={24} y={564} text="月亮在动：只有黑白两色的网点" small white ref={keep(words)} />
      <Label x={24} y={564} text="停下来，等 1 秒" small white ref={keep(words)} />
      <Label x={24} y={564} text="补成 16 级灰" small white ref={keep(words)} />
      <Item x={208} y={570} w={104} h={12} line={1} lineColor="#ffffff" ref={keep(bar)} />
      {Array.from({ length: 10 }, (_, i) => (
        <Item x={210 + i * 10} y={572} w={10} h={8} color="#ffffff" ref={keep(bar)} />
      ))}
    </>
  );
}

// ---- 7. Side by side, then the new way alone ----------------------------------------------

const DISC = 48;
/** Top of the ball `t` frames after it starts. */
const height = (t: number) => Math.round(144 + (1 - Math.cos((t * Math.PI) / 120)) * 136);
const STRIPS = 22;
const WAVE = [32, 96, 160, 224, 288];

function Both() {
  const still: NodeMirror[] = [];
  const flash: NodeMirror[] = [];
  const wave: NodeMirror[] = [];
  let left!: NodeMirror;
  let right!: NodeMirror;
  const [old, setOld] = createSignal("0");
  const [drawn, setDrawn] = createSignal("0");
  const START = 60;
  const END = 336;
  at("both", 0, () => { setOld("0"); setDrawn("0"); jump(left, "translateY", height(0)); jump(right, "translateY", height(0)); });
  inTurn("both", 24, 2, still);
  at("both", 40, () => show(left, right));
  during("both", START, END, (t) => {
    jump(right, "translateY", height(t));
    if (t % 10 === 0 || t === END - START - 1) setDrawn(String(t + 1));
    // The old way: black, then white with the next place of the ball. A real
    // refresh takes the whole screen, so the left half is drawn like one.
    const round = t % REFRESH;
    const count = Math.floor(t / REFRESH);
    if ((count + 1) * REFRESH > END - START) return;
    if (round < 11) show(flash[round], flash[round + 11]);
    if (round === 14) jump(left, "translateY", height(t + REFRESH - 14));
    if (round >= 17 && round < 28) hide(flash[round - 17], flash[round - 6]);
    if (round === REFRESH - 1) setOld(String(count + 1));
  });
  at("all", 0, () => hide(left, ...flash));
  at("all", 0, () => hide(right));
  inTurn("all", 2, 1, still, hide);
  const swing = (t: number, i: number) => Math.round(288 + 128 * Math.sin((t * Math.PI) / 96 - i * 0.7));
  inTurn("all", 10, 3, wave);
  during("all", 8, 236, (t) => wave.forEach((node, i) => jump(node, "translateY", swing(t, i))));
  return (
    <>
      <Caption lines={["同一块屏，", "换一种驱动方法"]} from="both" to={["all", 236]} />
      <Item x={170} y={128} w={2} h={480} color="#000000" ref={keep(still)} />
      <Item x={0} y={480} w={W} h={2} color="#000000" ref={keep(still)} />
      <Label x={24} y={488} text="老办法画了" small ref={keep(still)} />
      <Label x={192} y={488} text="新办法画了" small ref={keep(still)} />
      <Item x={24} y={512} w={112} h={72} ref={keep(still)}><Text class="text-[60px] font-digits text-black">{old()}</Text></Item>
      <Item x={192} y={512} w={112} h={72} ref={keep(still)}><Text class="text-[60px] font-digits text-black">{drawn()}</Text></Item>
      <Label x={140} y={552} text="次" small ref={keep(still)} />
      <Label x={312} y={552} text="次" small ref={keep(still)} />
      <Item x={64} y={0} w={DISC} h={DISC} radius={DISC / 2} color="#000000" ref={(node) => { left = node; }} />
      <Item x={240} y={0} w={DISC} h={DISC} radius={DISC / 2} color="#000000" ref={(node) => { right = node; }} />
      {Array.from({ length: STRIPS }, (_, i) => (
        <Item x={0} y={128 + i * 16} w={170} h={16} color="#000000" ref={keep(flash)} />
      ))}
      {WAVE.map((x) => <Item x={x} y={0} w={32} h={32} radius={16} color="#000000" ref={keep(wave)} />)}
    </>
  );
}

// ---- The end -------------------------------------------------------------------------------

function End() {
  const strips: NodeMirror[] = [];
  const words: NodeMirror[] = [];
  for (let row = 0; row < 38; ++row)
    at("end", Math.floor(Math.abs(row - 18.5)), () => show(strips[row]));
  inTurn("end", 30, 12, words);
  return (
    <>
      {Array.from({ length: 38 }, (_, row) => (
        <Item x={0} y={row * 16} w={W} h={16} color="#000000" ref={keep(strips)} />
      ))}
      <Item x={24} y={224} ref={keep(words)}><Text class="text-[60px] font-brand text-white">PocketJS</Text></Item>
      <Item x={24} y={312} w={294} h={4} color="#ffffff" ref={keep(words)} />
      <Label x={24} y={332} text="每个像素，自己计数" white ref={keep(words)} />
      <Item x={24} y={560} ref={keep(words)}>
        <Text class="text-[16px] font-brand text-white">SF32LB57 · E0470A03 · 85 Hz</Text>
      </Item>
    </>
  );
}

/** From a frame to the first change of the ink one sees. */
const INK_MS = 40;
/** Of 15. */
const VOLUME = 10;

/** Frames the film may be away from the clock. */
const DRIFT = 2;

/** Plays once, then clears the screen and shows the list. KEY1 plays it again, at any time.
 * A frame is a step, until the board has dropped some: then the film follows the
 * clock, to keep time with its music. */
export function App() {
  let now = -LEAD;
  let started: number | undefined;
  let playing = true;
  let list!: List;
  /** Frames until the list opens, 0 for none. */
  let listIn = 0;
  /** Frames until the full refresh, 0 for none. */
  let refreshIn = 0;
  let held: number = BTN.CROSS;
  let lit = false;
  const begin = () => {
    now = -LEAD;
    playing = true;
    started = milliseconds();
    if (started !== undefined) playTrack(started + (LEAD * 1000) / 60 + INK_MS, VOLUME);
  };
  const clear = () => {
    list.close();
    hideAll();
    refreshIn = WHITE;
    listIn = 0;
  };
  onFrame((buttons: number) => {
    if (built.length > 0) {
      for (const run of built.splice(0)) run();
      begin();
    }
    lit ||= setFrontlight(100, "cool");
    if (refreshIn > 0 && --refreshIn === 0) refreshPanel();
    const pressed = buttons & ~held;
    held = buttons;
    if ((pressed & BTN.CROSS) !== 0) {
      clear();
      begin();
    }
    if (listIn > 0 && --listIn === 0) list.open();
    list.step();
    if (!playing) return;
    const clock = milliseconds();
    let due = now + 1;
    if (clock !== undefined && started !== undefined) {
      const real = Math.round(((clock - started) * 60) / 1000) - LEAD;
      if (real > due + DRIFT) due = real;
      if (real < due - DRIFT) due = now;
    }
    if (due >= LENGTH) {
      clear();
      playing = false;
      // The panel takes no changes during the full refresh.
      listIn = WHITE + REFRESH + 4;
      return;
    }
    while (now < due) play(++now);
  });
  return (
    <View class="w-full h-full bg-white overflow-hidden">
      <Problem />
      <Why />
      <Counts />
      <Turn />
      <Gray />
      <Both />
      <End />
      <FactList ref={(it) => { list = it; }} />
    </View>
  );
}
