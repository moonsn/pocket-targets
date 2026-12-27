// The speaker of the SF32LB57 e-paper board, for applications. They need
// `sifliSf32lb57EpdGyd7n6Speaker` in `compose({ modules })` and a module of their
// own that gives it a track; without them, and on other hosts, nothing plays.
interface Speaker {
  play(at: number, volume: number): boolean;
  stop(): void;
}

const speaker = (): Speaker | undefined => (globalThis as { epaperSpeaker?: Speaker }).epaperSpeaker;

/**
 * Play the track so that its start is heard at `at`, a time of `milliseconds()`
 * from the board's controls. The amplifier needs about 0.3 s before that; when
 * `at` has passed, the track starts in its middle. Volume is 0 to 15. False
 * when there is nothing to play.
 */
export function playTrack(at: number, volume = 10): boolean {
  return speaker()?.play(Math.max(0, Math.round(at)), Math.max(0, Math.min(15, Math.round(volume)))) ?? false;
}

export function stopTrack(): void {
  speaker()?.stop();
}
