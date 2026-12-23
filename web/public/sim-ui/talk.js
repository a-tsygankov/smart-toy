export const DEFAULT_TIMING = { tapMs: 350, tailMinMs: 700, quietMs: 900, tailMaxMs: 3000, maxMs: 45000 };
/**
 * The talk button without the button. Hold it and let go, or press it briefly
 * to start and press again to stop. It keeps listening for a moment after the
 * release, because people let go on their last word and recognisers lag. A
 * touch the system takes away (a call, the long-press menu) does not end the
 * turn: it goes on until the next press.
 */
export class TalkController {
    host;
    changed;
    now;
    phase = "idle";
    timing;
    startedAt = 0;
    releasedAt = 0;
    heardAt = 0;
    down = false;
    stopOnRelease = false;
    turn = 0;
    constructor(host, timing = {}, changed = () => { }, now = () => performance.now()) {
        this.host = host;
        this.changed = changed;
        this.now = now;
        this.timing = { ...DEFAULT_TIMING, ...timing };
    }
    get listening() { return this.phase !== "idle" && this.phase !== "closing"; }
    press() {
        if (this.down)
            return;
        this.down = true;
        this.stopOnRelease = false;
        if (this.phase === "idle")
            this.begin();
        else if (this.phase === "latched")
            this.stopOnRelease = true;
        else if (this.phase === "finishing") {
            // Pressed again before the turn was sent: the same turn goes on.
            this.startedAt = this.now() - this.timing.tapMs;
            this.go("holding");
        }
    }
    release() {
        if (!this.down)
            return;
        this.down = false;
        if (this.phase === "holding") {
            if (this.now() - this.startedAt < this.timing.tapMs)
                this.go("latched");
            else
                this.finish();
        }
        else if (this.phase === "latched" && this.stopOnRelease)
            this.finish();
    }
    /** The press was taken away, not let go. */
    lost() {
        this.down = false;
        if (this.phase === "holding")
            this.go("latched");
    }
    /** New words arrived: whoever talks is not done yet. */
    heard() { this.heardAt = this.now(); }
    /** Throws the turn away. */
    abort() {
        if (this.phase === "idle")
            return;
        ++this.turn;
        this.go("idle");
        this.host.cancel();
    }
    /** Call often (every 50 ms or so). */
    tick() {
        const now = this.now();
        if (this.phase === "holding" || this.phase === "latched") {
            if (now - this.startedAt >= this.timing.maxMs)
                this.close();
        }
        else if (this.phase === "finishing") {
            const since = now - this.releasedAt;
            const quiet = now - Math.max(this.heardAt, this.releasedAt - this.timing.quietMs + this.timing.tailMinMs);
            if (since >= this.timing.tailMaxMs || (since >= this.timing.tailMinMs && quiet >= this.timing.quietMs))
                this.close();
        }
    }
    begin() {
        ++this.turn;
        this.startedAt = this.now();
        this.heardAt = 0;
        this.go("holding");
        this.host.begin();
    }
    finish() {
        this.releasedAt = this.now();
        this.go("finishing");
    }
    close() {
        const turn = this.turn;
        this.go("closing");
        const done = () => {
            if (this.turn !== turn || this.phase !== "closing")
                return;
            this.go("idle");
            if (this.down)
                this.begin(); // already pressed for the next turn
        };
        Promise.resolve()
            .then(() => (this.turn === turn ? this.host.end() : undefined))
            .then(done, (e) => { console.warn("talk", e); done(); });
    }
    go(phase) {
        if (phase === this.phase)
            return;
        this.phase = phase;
        this.changed(phase);
    }
}
