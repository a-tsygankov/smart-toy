// TinyASR away from the page's own thread. In: { turn, samples, lang }. Out:
// { got, of } while it loads, { ready }, { failed }, { turn, text, ms } or
// { turn, error }. The sound stays in this browser.
import { Engine } from "./engine.js";
import { hear } from "./hear.js";

const MODEL = ["model.0.bin", "model.1.bin"]; // one packed file; Cloudflare takes 25 MB at most
const of = 36.2e6;
let got = 0, told = 0;

async function load(name) {
  const r = await fetch(new URL("./model/" + name, import.meta.url));
  if (!r.ok || !r.body) throw new Error(`${name}: HTTP ${r.status}`);
  const chunks = [];
  for (const reader = r.body.getReader(); ;) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    got += value.length;
    if (got - told > 5e5) { told = got; postMessage({ got: Math.min(got, of), of }); }
  }
  return new Blob(chunks);
}
const unpack = async (parts) =>
  new Uint8Array(await new Response(new Blob(parts).stream().pipeThrough(new DecompressionStream("gzip"))).arrayBuffer());

async function program() {
  // The faster build where the browser has relaxed SIMD: the same results.
  for (const name of ["tinyasr-relaxed.wasm", "tinyasr.wasm"]) {
    const bytes = await (await load(name)).arrayBuffer();
    if (WebAssembly.validate(bytes)) return WebAssembly.compile(bytes);
  }
  throw new Error("this browser is too old for it");
}

async function start() {
  const [module, vad, ...model] = await Promise.all([program(), load("vad.bin"), ...MODEL.map(load)]);
  return new Engine(module, await unpack(model), await unpack([vad]));
}

const engine = start();
engine.then(() => postMessage({ ready: true }), (e) => postMessage({ failed: String(e?.message ?? e) }));

onmessage = async ({ data: { turn, samples, lang } }) => {
  const t0 = performance.now();
  try {
    const text = hear(await engine, samples, lang);
    postMessage({ turn, text, ms: Math.round(performance.now() - t0) });
  } catch (e) { postMessage({ turn, error: String(e?.message ?? e) }); }
};
