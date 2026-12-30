// Listening with TinyASR in this browser: the page's side of listen/worker.js,
// and one turn of the talk button. No DOM; tested in web/test/own-ears.test.mjs.

const WAIT_MS = 30000, MIC_MS = 8000, STALL_MS = 60000;
const KEY = "toy.listening";

/** "browser" or "tiny". Without a choice, or without the browser's own service: what there is. */
export function savedListening(storage, browserCan) {
  if (!browserCan) return "tiny";
  try { return storage.getItem(KEY) === "tiny" ? "tiny" : "browser"; } catch { return "browser"; }
}
/** Whether to load TinyASR with the page. Where it is only the last resort, its 36 MB wait for the first press. */
export function wantsTiny(storage) {
  try { return storage.getItem(KEY) === "tiny"; } catch { return false; }
}
export function saveListening(storage, value) {
  try { storage.setItem(KEY, value); } catch { /* this visit only */ }
}

export class OwnEars {
  /** changed(): the state is another one. */
  constructor(makeWorker, changed = () => {}, waitMs = WAIT_MS, stallMs = STALL_MS) {
    Object.assign(this, { makeWorker, changed, waitMs, stallMs, stall: 0, state: "off", percent: 0, error: "", worker: null, asked: null, count: 0 });
  }

  /** Loads it unless it is here already; after a failure it tries again. */
  load() {
    if (this.state === "loading" || this.state === "ready") return;
    this.percent = 0;
    this.#to("loading");
    try { this.worker = this.makeWorker(); } catch (e) { return this.#fail(String(e?.message ?? e)); }
    this.worker.onmessage = ({ data }) => this.#hear(data);
    this.worker.onerror = (e) => this.#fail(e.message || "it did not start");
    this.#watch();
  }

  /** The words in samples at 16 kHz; throws when it cannot listen now. */
  words(samples, lang) {
    this.asked?.({ error: "another turn began" });
    if (this.state !== "ready") return Promise.reject(new Error("not ready"));
    const turn = ++this.count;
    return new Promise((done, failed) => {
      const timer = setTimeout(() => this.#fail("no answer in time"), this.waitMs);
      this.asked = ({ text, error }) => {
        clearTimeout(timer);
        this.asked = null;
        if (error) failed(new Error(error)); else done(text);
      };
      this.worker.postMessage({ turn, samples, lang }, [samples.buffer]);
    });
  }

  /** Gives the memory back. */
  stop() {
    this.#end("stopped");
    this.#to("off");
  }

  #hear(m) {
    if (m.ready) { clearTimeout(this.stall); this.#to("ready"); }
    else if (m.failed) this.#fail(m.failed);
    // After a crash in the WebAssembly its memory cannot be trusted: load it anew.
    else if (m.error) this.#fail(m.error);
    else if (m.of) {
      this.#watch();
      const percent = Math.floor((100 * m.got) / m.of);
      if (percent !== this.percent) { this.percent = percent; this.changed(); }
    } else if (m.turn === this.count) this.asked?.(m);
  }
  /** A download that stands still counts as failed, so that a press tries again. */
  #watch() {
    clearTimeout(this.stall);
    this.stall = setTimeout(() => this.#fail("the download stopped"), this.stallMs);
  }
  #end(why) {
    clearTimeout(this.stall);
    this.worker?.terminate();
    this.worker = null;
    this.asked?.({ error: why });
  }
  #fail(error) {
    this.error = error;
    this.#end(error);
    this.#to("failed");
  }
  #to(state) {
    if (state === "ready" || state === "loading") this.error = "";
    if (this.state === state) return;
    this.state = state;
    this.changed();
  }
}

/** One turn: the same face as sim-ui's SpeechTurn. */
export class OwnTurn {
  confidence = -1;
  restarts = 0;
  #over = false;
  #cancelled = false;

  /** o: { ears, lang, record, onError }. record(): a promise of { stop(): samples at 16 kHz, cancel() }. */
  constructor(o) {
    this.o = o;
    this.recording = Promise.resolve().then(o.record);
    this.recording.catch((e) => {
      if (!this.#over) o.onError(e?.name === "NotAllowedError" ? "not-allowed" : e?.name === "NotFoundError" ? "audio-capture" : String(e?.message ?? e));
    });
  }
  async stop() {
    let recording;
    // The browser may still be asking the person whether it may listen.
    let timer;
    const late = new Promise((done) => { timer = setTimeout(done, this.o.micMs ?? MIC_MS); });
    try { recording = await Promise.race([this.recording, late]); } catch { return ""; } finally { clearTimeout(timer); } // already told
    if (this.#over) return "";
    if (!recording) {
      this.o.onError("the microphone did not start");
      this.cancel();
      return "";
    }
    this.#over = true;
    try {
      const samples = await recording.stop();
      if (!samples.length) throw new Error("no sound came from the microphone");
      if (this.#cancelled) return "";
      return await this.o.ears.words(samples, this.o.lang);
    } catch (e) {
      if (!this.#cancelled) this.o.onError(String(e?.message ?? e));
      return "";
    }
  }
  /** Also while the words are being recognised: then their errors concern nobody. */
  cancel() {
    this.#cancelled = true;
    if (this.#over) return;
    this.#over = true;
    this.recording.then((r) => r.cancel(), () => {});
  }
}

/** Records the microphone through the page's AudioContext. */
export async function recordMic(audio, rate = 16000) {
  const stream = await navigator.mediaDevices.getUserMedia({ audio: { channelCount: 1, echoCancellation: true, noiseSuppression: true, autoGainControl: true } });
  const off = () => { for (const t of stream.getTracks()) t.stop(); };
  try {
    if (audio.state !== "running") audio.resume().catch(() => {});
    await audio.audioWorklet.addModule("/listen/tap.js"); // once, however often it is asked
    const from = audio.createMediaStreamSource(stream), tap = new AudioWorkletNode(audio, "toy-tap", { numberOfOutputs: 0 });
    const chunks = [];
    tap.port.onmessage = ({ data }) => chunks.push(data);
    from.connect(tap);
    const end = () => { from.disconnect(); tap.port.onmessage = null; tap.port.postMessage("end"); off(); };
    return {
      cancel: end,
      async stop() {
        end();
        const n = chunks.reduce((sum, c) => sum + c.length, 0);
        if (!n) return new Float32Array(0);
        const all = audio.createBuffer(1, n, audio.sampleRate);
        let at = 0;
        for (const c of chunks) { all.copyToChannel(c, 0, at); at += c.length; }
        // The browser's own resampler.
        const other = new OfflineAudioContext(1, Math.max(1, Math.ceil((n * rate) / audio.sampleRate)), rate), src = other.createBufferSource();
        src.buffer = all;
        src.connect(other.destination);
        src.start();
        return (await other.startRendering()).getChannelData(0).slice();
      },
    };
  } catch (e) { off(); throw e; }
}
