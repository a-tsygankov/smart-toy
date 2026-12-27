// The page's side of the Russian voice in tts-ru/worker.js: starts it, asks it
// for lines and gives up in time, so that a line never waits for a voice that
// does not come. No DOM; tested in web/test/tiny-voice.test.mjs.

export const TINY_VOICES = ["F1", "F2", "F3", "F4", "F5"];
const WAIT_MS = 6000, SETTLE_MS = 4000;

export class TinyVoice {
  /** changed(): the state is another one. */
  constructor(makeWorker, changed = () => {}, waitMs = WAIT_MS) {
    Object.assign(this, { makeWorker, changed, waitMs, state: "off", percent: 0, error: "", worker: null, asked: null, count: 0, waiting: [] });
  }

  /** Waits while it loads, but not longer than ms. */
  settled(ms = SETTLE_MS) {
    if (this.state !== "loading") return Promise.resolve();
    return new Promise((done) => {
      const timer = setTimeout(done, ms);
      this.waiting.push(() => { clearTimeout(timer); done(); });
    });
  }

  /** Loads it unless it is here already; after a failure it tries again. */
  load() {
    if (this.state === "loading" || this.state === "ready") return;
    this.#to("loading");
    this.percent = 0;
    try { this.worker = this.makeWorker(); } catch (e) { return this.#fail(String(e?.message ?? e)); }
    this.worker.onmessage = ({ data }) => this.#hear(data);
    this.worker.onerror = (e) => this.#fail(e.message || "the voice did not start");
  }

  /** Samples at 16 kHz with the time they took; null when it cannot say the line now. */
  say(text, voice) {
    this.asked?.(null);
    if (this.state !== "ready") return Promise.resolve(null);
    const line = ++this.count;
    return new Promise((done) => {
      const timer = setTimeout(() => this.#fail("the voice did not answer in time"), this.waitMs);
      this.asked = (answer) => { clearTimeout(timer); this.asked = null; done(answer); };
      this.worker.postMessage({ line, text, voice: Math.max(0, TINY_VOICES.indexOf(voice)) });
    });
  }

  /** Gives the memory back. */
  stop() {
    this.#end();
    this.#to("off");
  }

  #hear(m) {
    if (m.ready) this.#to("ready");
    else if (m.failed) this.#fail(m.failed);
    else if (m.of) {
      const percent = Math.floor((100 * m.got) / m.of);
      if (percent !== this.percent) { this.percent = percent; this.changed(); }
    } else if (m.line === this.count) {
      if (m.error) this.error = m.error;
      this.asked?.(m.pcm ? { pcm: m.pcm, ms: m.ms } : null);
    }
  }
  #end() {
    this.worker?.terminate();
    this.worker = null;
    this.asked?.(null);
  }
  #fail(error) {
    this.error = error;
    this.#end();
    this.#to("failed");
  }
  #to(state) {
    if (state === "ready" || state === "loading") this.error = "";
    if (this.state === state) return;
    this.state = state;
    if (state !== "loading") for (const done of this.waiting.splice(0)) done();
    this.changed();
  }
}
