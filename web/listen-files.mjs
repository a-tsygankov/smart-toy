// Puts what the page listens with into public/listen/model/: TinyASR's
// WebAssembly and its model for Russian, English and Ukrainian, from a pinned
// commit. Runs after npm ci. --check: fail when something is missing or wrong.
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

// Must match toy/backends/sim/third_party/tinyasr/tinyasr.h and toy/tools/get-stt.*.
const COMMIT = "c2e03f26442ab2e4b9e14c3919a85eede2f86d84";
const FROM = `https://raw.githubusercontent.com/dkaraush/tinyasr/${COMMIT}/`;
const PART = 20 * 1024 * 1024; // Cloudflare takes files up to 25 MB
const FILES = [
  { from: "models/en-ru-uk.tzf.gz", to: ["model.0.bin", "model.1.bin"], sha: "5215d4e6c90b9c119f1267862d83833ba5b6ea9c28c5df4ebefe4265e26f2f53" },
  { from: "models/silero_vad.onnx.gz", to: ["vad.bin"], sha: "4f4fd094f7d05a852d037c5c190c91fd2c0b87047f4f788da63ad7322e7fbc13" },
  { from: "web/tinyasr.wasm", to: ["tinyasr.wasm"], sha: "feaf674f85b66ff80243397f3c10f103d5eef92ffae277490601ea45af2eb0e7" },
  { from: "web/tinyasr-relaxed.wasm", to: ["tinyasr-relaxed.wasm"], sha: "02f5b68c069a71596817992adfdfeb1657e979b39fdb9463c48ecbef7acf1e1d" },
  { from: "LICENSE", to: ["LICENSE"], sha: "cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30" },
];
const to = join(import.meta.dirname, "public", "listen", "model");
const sha = (bytes) => createHash("sha256").update(bytes).digest("hex");
const here = (f) => f.to.every((name) => existsSync(join(to, name))) && sha(Buffer.concat(f.to.map((name) => readFileSync(join(to, name))))) === f.sha;

async function get(f) {
  if (here(f)) return;
  const r = await fetch(FROM + f.from, { signal: AbortSignal.timeout(120000) });
  if (!r.ok) throw new Error(`HTTP ${r.status}`);
  const bytes = Buffer.from(await r.arrayBuffer());
  if (sha(bytes) !== f.sha) throw new Error("another file than expected (SHA-256)");
  f.to.forEach((name, i) => writeFileSync(join(to, name), i === f.to.length - 1 ? bytes.subarray(i * PART) : bytes.subarray(i * PART, (i + 1) * PART)));
}

mkdirSync(to, { recursive: true });
const problems = [];
await Promise.all(FILES.map((f) => get(f).catch((e) => problems.push(`${f.from}: ${e.message}`))));
if (problems.length) {
  console.warn(`TinyASR will not listen on the page: ${problems.join("; ")}. Try again: node listen-files.mjs`);
  if (process.argv.includes("--check")) process.exitCode = 1;
}
