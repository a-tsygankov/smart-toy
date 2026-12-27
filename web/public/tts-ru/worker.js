// The page's Russian voice, away from the page's own thread: tiny-voca-ru on
// ONNX Runtime (WebAssembly). In: { line, text, voice }. Out: { got, of } while
// it loads, { ready }, { failed }, { line, pcm, ms } or { line, error }.
import * as ort from "./model/ort.mjs";
import { Speaker } from "./speaker.js";
import { Stress } from "./stress.js";

const at = (name) => new URL("./model/" + name, import.meta.url).href;
// Sizes unpacked, for the progress; the server may send them packed.
const PARTS = { "ort.wasm": 14.8e6, "model.onnx": 8.2e6, "stress.txt.gz": 1.4e6, "accent.onnx": 0.8e6 };
const of = Object.values(PARTS).reduce((a, b) => a + b);
let got = 0, told = 0;

async function load(name) {
  const r = await fetch(at(name));
  if (!r.ok || !r.body) throw new Error(`${name}: HTTP ${r.status}`);
  const chunks = [];
  for (const reader = r.body.getReader(); ;) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    got += value.length;
    if (got - told > 5e5) { told = got; postMessage({ got: Math.min(got, of), of }); }
  }
  return new Uint8Array(await new Blob(chunks).arrayBuffer());
}
async function textOf(bytes) {
  // Some servers unpack a .gz on the way.
  if (bytes[0] !== 0x1f || bytes[1] !== 0x8b) return new TextDecoder().decode(bytes);
  return new Response(new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"))).text();
}

const longs = (list) => new ort.Tensor("int64", BigInt64Array.from(list, BigInt), [1, list.length]);
const one = (v) => new ort.Tensor("float32", Float32Array.of(v), [1]);

async function start() {
  const [wasm, model, words, accents] = await Promise.all(Object.keys(PARTS).map(load));
  ort.env.wasm.numThreads = 1; // small enough, and the toy has threads of its own
  ort.env.wasm.wasmBinary = wasm.buffer;
  const options = { executionProviders: ["wasm"] };
  const voice = await ort.InferenceSession.create(model, options), accent = await ort.InferenceSession.create(accents, options);
  const speaker = new Speaker(new Stress(await textOf(words)),
    async (ids) => {
      const input = longs(ids), { logits } = await accent.run({
        input_ids: input, attention_mask: longs(ids.map(() => 1)), token_type_ids: longs(ids.map(() => 0)) });
      return { data: logits.data, width: logits.dims[2] };
    },
    async (ids, stress, n) => {
      const { audio, durations } = await voice.run({
        tokens: longs(ids), stress: longs(stress), voice: new ort.Tensor("int64", BigInt64Array.of(BigInt(n)), [1]),
        speed: one(1), pitch_shift: one(0), pitch_range: one(1) });
      return { audio: audio.data, frames: [...durations.data].reduce((a, b) => a + Number(b), 0) };
    });
  await speaker.say("Привет, я тут.", 0); // the first run is the slowest
  return speaker;
}

const speaker = start();
speaker.then(() => postMessage({ ready: true }), (e) => postMessage({ failed: String(e?.message ?? e) }));

let newest = 0, queue = Promise.resolve();
onmessage = ({ data: { line, text, voice } }) => {
  newest = line;
  queue = queue.then(async () => {
    const t0 = performance.now();
    try {
      const pcm = await (await speaker).say(text, voice, () => line !== newest);
      postMessage({ line, pcm, ms: Math.round(performance.now() - t0) }, pcm ? [pcm.buffer] : []);
    } catch (e) { postMessage({ line, error: String(e?.message ?? e) }); }
  });
};
