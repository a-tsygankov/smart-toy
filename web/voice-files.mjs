// Puts what the page's Russian voice runs on into public/tts-ru/model/: the
// voice and stress models from toy/voices (Git LFS) and ONNX Runtime from
// node_modules. Runs after npm ci. --check: fail when something is missing.
import { copyFileSync, existsSync, mkdirSync, openSync, readSync, closeSync } from "node:fs";
import { join } from "node:path";

const web = import.meta.dirname, voices = join(web, "..", "toy", "voices"), to = join(web, "public", "tts-ru", "model");
const voice = join(voices, "tiny-voca-ru-supertonic"), front = join(voices, "tiny-voca-ru-frontend"), ort = join(web, "node_modules", "onnxruntime-web", "dist");
const FILES = {
  "model.onnx": join(voice, "int8", "model.onnx"),
  "accent.onnx": join(front, "accent.onnx"),
  "stress.txt.gz": join(front, "stress.txt.gz"),
  "ort.mjs": join(ort, "ort.wasm.bundle.min.mjs"),
  "ort.wasm": join(ort, "ort-wasm-simd-threaded.wasm"),
  "LICENSE": join(voice, "LICENSE"),
  "NOTICE": join(voice, "NOTICE"),
  "LICENSE-tiny-voca-ru": join(voice, "LICENSE-tiny-voca-ru"),
  "NOTICE-tiny-voca-ru": join(voice, "NOTICE-tiny-voca-ru"),
  "LICENSE-ruaccent": join(front, "LICENSE-ruaccent"),
};

// Without Git LFS a model is a short text that only names it.
function real(path) {
  if (!existsSync(path)) return false;
  const head = Buffer.alloc(24), f = openSync(path, "r");
  readSync(f, head, 0, 24, 0);
  closeSync(f);
  return !head.toString().startsWith("version https://git-lfs");
}

mkdirSync(to, { recursive: true });
for (const [name, from] of Object.entries(FILES)) if (real(from)) copyFileSync(from, join(to, name));
const missing = Object.keys(FILES).filter((name) => !real(join(to, name)));
if (missing.length) {
  console.warn(`The Russian voice will not work on the page: ${missing.join(", ")} missing (git lfs pull).`);
  if (process.argv.includes("--check")) process.exitCode = 1;
}
