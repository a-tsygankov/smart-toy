// A Russian line to samples: sentences, stress, phones, then the voice model.
// The models themselves are given to it, so this runs without a browser too.
// Follows tiny-voca-ru 0.2.3's infer.py (Apache-2.0, see NOTICE).
import { phonemes, spokenSentences, splitClause } from "./phonemes.js";
import { accentIds, stressFromLogits } from "./stress.js";

const MAX_TOKENS = 500; // 512 without a little room
const MAX_FRAMES = 3000, PEAK = 0.99;
export const VOICE_RATE = 24000, TOY_RATE = 16000;

export class Speaker {
  /**
   * stress: a Stress. accent(ids): the word model's { data, width }.
   * voice(ids, stress, n): the voice model's { audio, frames }.
   */
  constructor(stress, accent, voice) {
    Object.assign(this, { stress, accent, voice });
  }

  /** Samples at the toy's rate; null when there is nothing to say. over(): true once nobody needs the line. */
  async say(text, n, over = () => false) {
    const parts = [];
    const read = async (piece) => {
      for (const w of this.stress.unknownWords(piece)) {
        const { data, width } = await this.accent(accentIds(w));
        this.stress.learn(w, stressFromLogits(w, data, width));
      }
      const p = phonemes(this.stress.accentuate(piece));
      if (!p || over()) return;
      if (p.ids.length <= MAX_TOKENS) {
        const { audio, frames } = await this.voice(p.ids, p.stress, n);
        if (frames <= MAX_FRAMES) return void parts.push(audio);
      }
      const halves = splitClause(piece);
      if (!halves.length) throw new Error("one word is too long to say");
      for (const half of halves) await read(half);
    };
    for (const sentence of spokenSentences(text)) await read(sentence);
    return parts.length && !over() ? toPcm16(toToyRate(join(parts))) : null;
  }
}

function join(parts) {
  const all = new Float32Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) { all.set(p, at); at += p.length; }
  return all;
}

// 24 to 16 kHz, a low-pass filter first: every second output sample falls
// between two input ones, so two sets of weights are enough.
const SIDE = 24, CUT = 7400 / (VOICE_RATE / 2);
const weights = [0, 0.5].map((shift) => {
  const w = Float32Array.from({ length: 2 * SIDE }, (_, k) => {
    const x = k - SIDE + 1 - shift, window = 0.5 + 0.5 * Math.cos((Math.PI * x) / SIDE);
    return (x === 0 ? CUT : Math.sin(Math.PI * CUT * x) / (Math.PI * x)) * window;
  });
  const sum = w.reduce((a, b) => a + b);
  return w.map((v) => v / sum);
});
export function toToyRate(x) {
  const out = new Float32Array(Math.floor((x.length * 2) / 3));
  for (let i = 0; i < out.length; i++) {
    const at = Math.floor(i * 1.5), w = weights[i & 1];
    let sum = 0;
    for (let k = 0; k < w.length; k++) sum += (x[at + k - SIDE + 1] ?? 0) * w[k];
    out[i] = sum;
  }
  return out;
}
export function toPcm16(x) {
  let loudest = 0;
  for (const v of x) loudest = Math.max(loudest, Math.abs(v));
  const gain = 32767 * (loudest > PEAK ? PEAK / loudest : 1);
  return Int16Array.from(x, (v) => Math.round(v * gain));
}
