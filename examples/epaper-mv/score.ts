// The clock of the film: 120 beats a minute at 60 frames a second. The music
// has the same bars; frame 0 is its first sample.
export const BEAT = 30;
export const BAR = 4 * BEAT;

/** Where each shot starts, in bars. */
export const SHOTS = {
  /** The old way: a full refresh for every step of a ball. */
  problem: 0,
  /** One pixel: 12 pushes until it is black. */
  why: 4,
  /** Four pixels on one count. */
  shared: 9,
  /** The same four, each on its own count. */
  own: 14,
  /** Another color is asked for halfway. */
  turn: 18,
  /** Dots while it moves, grays when it is still. */
  gray: 23,
  /** Both ways side by side. */
  both: 28,
  /** The new way alone. */
  all: 31,
  end: 33,
} as const;
export type Shot = keyof typeof SHOTS;

export const LENGTH = 35.5 * BAR;

/** Frames of a push in the slow motion of `why`, and of the shots after it. The
 * panel takes 11.7 ms for one: 43 and 21 times slower. */
export const SLOW_PUSH = BEAT;
export const PUSH = BEAT / 2;
/** Frames of a full refresh: 0.56 s. */
export const REFRESH = 34;
/** Frames of `problem` in which the old way redraws the screen. */
export const REDRAWS = [120, 210, 300] as const;
/** The first push in each of the slow shots. */
export const FIRST_PUSH = { why: 120, shared: 120, own: 60, turn: 120 } as const;
/** The push at which each of the four pixels is asked to turn black. */
export const ASKED = [0, 3, 6, 9] as const;
/** The push at which `turn` asks for white. */
export const TURNED = 6;
