import type { TalkHost, TalkPhase, TalkTiming } from "./types.js";

export const DEFAULT_TIMING: TalkTiming = { tapMs: 350, tailMinMs: 700, quietMs: 900, tailMaxMs: 3000, maxMs: 45000 };

/**
 * The talk button without the button. Hold it and let go, or press it briefly
 * to start and press again to stop. It keeps listening for a moment after the
 * release, because people let go on their last word and recognisers lag. A
 * touch the system takes away (a call, the long-press menu) does not end the
 * turn: it goes on until the next press.
 */
export class TalkController {
  phase: TalkPhase = "idle";
  private readonly timing: TalkTiming;
  private startedAt = 0;
  private releasedAt = 0;
  private heardAt = 0;
  private down = false;
  private stopOnRelease = false;
  private turn = 0;

  constructor(
    private readonly host: TalkHost,
    timing: Partial<TalkTiming> = {},
    private readonly changed: (phase: TalkPhase) => void = () => {},
    private readonly now: () => number = () => performance.now(),
  ) {
    this.timing = { ...DEFAULT_TIMING, ...timing };
  }

  get listening(): boolean { return this.phase !== "idle" && this.phase !== "closing"; }

  press(): void {
    if (this.down) return;
    this.down = true;
    this.stopOnRelease = false;
    if (this.phase === "idle") this.begin();
    else if (this.phase === "latched") this.stopOnRelease = true;
    else if (this.phase === "finishing") {
      // Pressed again before the turn was sent: the same turn goes on.
      this.startedAt = this.now() - this.timing.tapMs;
      this.go("holding");
    }
  }

  release(): void {
    if (!this.down) return;
    this.down = false;
    if (this.phase === "holding") {
      if (this.now() - this.startedAt < this.timing.tapMs) this.go("latched");
      else this.finish();
    } else if (this.phase === "latched" && this.stopOnRelease) this.finish();
  }

  /** The press was taken away, not let go. */
  lost(): void {
    this.down = false;
    if (this.phase === "holding") this.go("latched");
  }

  /** New words arrived: whoever talks is not done yet. */
  heard(): void { this.heardAt = this.now(); }

  /** Throws the turn away. */
  abort(): void {
    if (this.phase === "idle") return;
    ++this.turn;
    this.go("idle");
    this.host.cancel();
  }

  /** Call often (every 50 ms or so). */
  tick(): void {
    const now = this.now();
    if (this.phase === "holding" || this.phase === "latched") {
      if (now - this.startedAt >= this.timing.maxMs) this.close();
    } else if (this.phase === "finishing") {
      const since = now - this.releasedAt;
      const quiet = now - Math.max(this.heardAt, this.releasedAt - this.timing.quietMs + this.timing.tailMinMs);
      if (since >= this.timing.tailMaxMs || (since >= this.timing.tailMinMs && quiet >= this.timing.quietMs)) this.close();
    }
  }

  private begin(): void {
    ++this.turn;
    this.startedAt = this.now();
    this.heardAt = 0;
    this.go("holding");
    this.host.begin();
  }

  private finish(): void {
    this.releasedAt = this.now();
    this.go("finishing");
  }

  private close(): void {
    const turn = this.turn;
    this.go("closing");
    const done = () => {
      if (this.turn !== turn || this.phase !== "closing") return;
      this.go("idle");
      if (this.down) this.begin(); // already pressed for the next turn
    };
    Promise.resolve()
      .then(() => (this.turn === turn ? this.host.end() : undefined))
      .then(done, (e) => { console.warn("talk", e); done(); });
  }

  private go(phase: TalkPhase): void {
    if (phase === this.phase) return;
    this.phase = phase;
    this.changed(phase);
  }
}
