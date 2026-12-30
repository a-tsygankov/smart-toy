// TinyASR (WebAssembly) behind one call: samples in, words out. It is given its
// files, so this runs without a browser too. The C API: include/tinyasr.h at
// the commit in web/listen-files.mjs.

export const LISTEN_RATE = 16000;
const ERR = 256, BEAM = 4;

/** Its pieces of text to one line. */
export const lineOf = (pieces) => pieces.map((p) => p.text).join(" ").replace(/\s+/g, " ").trim();

export class Engine {
  /** module: a WebAssembly.Module; model, vad: the unpacked files. */
  constructor(module, model, vad) {
    this.x = new WebAssembly.Instance(module, { env: { now: () => performance.now() / 1000 } }).exports;
    const err = this.x.tinyasr_alloc(ERR), a = this.#put(model), v = this.#put(vad);
    try {
      this.models = this.x.tinyasr_load(a, model.length, v, vad.length, err, ERR);
      if (!this.models) throw new Error(this.#text(err) || "the model did not load");
    } finally {
      this.x.tinyasr_dealloc(a, model.length);
      this.x.tinyasr_dealloc(v, vad.length);
      this.x.tinyasr_dealloc(err, ERR);
    }
  }

  /** samples: Float32Array at 16 kHz, -1..1. lang: exactly one, "ru" or "en". */
  transcribe(samples, lang) {
    const { x } = this, err = x.tinyasr_alloc(ERR), code = new TextEncoder().encode(lang + "\0"), l = this.#put(code);
    const file = x.tinyasr_file_new(this.models, l, BEAM, err, ERR), why = file ? "" : this.#text(err);
    x.tinyasr_dealloc(l, code.length);
    x.tinyasr_dealloc(err, ERR);
    if (!file) throw new Error(why || "the model cannot listen in " + lang);
    const size = samples.length * 4, pcm = this.#put(new Uint8Array(samples.buffer, samples.byteOffset, size));
    try {
      const pieces = [];
      const drain = () => { for (let p; (p = x.tinyasr_file_next(file));) pieces.push(...JSON.parse(this.#text(p))); };
      x.tinyasr_file_push(file, pcm, samples.length);
      drain();
      x.tinyasr_file_finish(file);
      drain();
      return lineOf(pieces);
    } finally {
      x.tinyasr_dealloc(pcm, size);
      x.tinyasr_file_free(file);
    }
  }

  #put(bytes) {
    const p = this.x.tinyasr_alloc(bytes.length);
    new Uint8Array(this.x.memory.buffer).set(bytes, p);
    return p;
  }
  #text(p) {
    const m = new Uint8Array(this.x.memory.buffer);
    return new TextDecoder().decode(m.slice(p, m.indexOf(0, p)));
  }
}
