import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, readFileSync, statSync } from "node:fs";
import { OwnEars, OwnTurn, savedListening, saveListening, wantsTiny } from "../public/own-ears.js";
import { hear, hearWith } from "../public/listen/hear.js";
import { Engine } from "../public/listen/engine.js";

function setUp(waitMs, stallMs) {
  const made = [];
  const ears = new OwnEars(() => {
    const w = { sent: [], ended: false, postMessage(m) { this.sent.push(m); }, terminate() { this.ended = true; } };
    made.push(w);
    return w;
  }, () => {}, waitMs, stallMs);
  return { ears, made, tell: (data) => made.at(-1).onmessage({ data }) };
}
const sound = () => Float32Array.of(0.5, -0.5);

test("the browser listens by default where it can, TinyASR elsewhere", () => {
  const kept = new Map(), storage = { getItem: (k) => kept.get(k) ?? null, setItem: (k, v) => kept.set(k, v) };
  assert.equal(savedListening(storage, true), "browser");
  assert.equal(savedListening(storage, false), "tiny");
  assert.equal(wantsTiny(storage), false); // 36 MB: not before somebody wants to talk
  saveListening(storage, "tiny");
  assert.equal(wantsTiny(storage), true);
  assert.equal(savedListening(storage, true), "tiny");
  assert.equal(savedListening({ getItem() { throw new Error("no"); } }, true), "browser");
});

test("it loads, listens, fails and tries again", async () => {
  const { ears, made, tell } = setUp();
  await assert.rejects(ears.words(sound(), "ru"));
  ears.load();
  ears.load();
  assert.equal(made.length, 1);
  tell({ got: 1, of: 4 });
  assert.equal(ears.percent, 25);
  tell({ ready: true });
  const said = ears.words(sound(), "ru");
  assert.deepEqual([made[0].sent[0].turn, made[0].sent[0].lang], [1, "ru"]);
  tell({ turn: 1, text: "Да.", ms: 5 });
  assert.equal(await said, "Да.");
  const lost = ears.words(sound(), "en");
  tell({ failed: "HTTP 404" });
  await assert.rejects(lost, /404/);
  assert.deepEqual([ears.state, made[0].ended], ["failed", true]);
  ears.load();
  assert.deepEqual([ears.state, made.length], ["loading", 2]);
  ears.stop();
});

test("a crash while it listens loads it anew at the next press", async () => {
  const { ears, made, tell } = setUp();
  ears.load();
  tell({ ready: true });
  const said = ears.words(sound(), "ru");
  tell({ turn: 1, error: "unreachable" });
  await assert.rejects(said, /unreachable/);
  assert.deepEqual([ears.state, made[0].ended], ["failed", true]);
  ears.load();
  tell({ ready: true });
  assert.deepEqual([ears.state, made.length], ["ready", 2]);
});

test("a download that stands still fails, a slow one does not", async () => {
  const { ears, tell } = setUp(undefined, 60);
  const wait = (ms) => new Promise((done) => setTimeout(done, ms));
  ears.load();
  for (let got = 1; got < 6; ++got) { await wait(25); tell({ got, of: 9 }); }
  assert.equal(ears.state, "loading");
  await wait(150);
  assert.deepEqual([ears.state, ears.error], ["failed", "the download stopped"]);
  ears.load();
  tell({ ready: true });
  await wait(150);
  assert.equal(ears.state, "ready");
});

test("Stop while the words are recognised or the browser asks: no error, and the next turn is heard", async () => {
  const { ears, made, tell } = setUp();
  ears.load();
  tell({ ready: true });
  const errors = [], onError = (e) => errors.push(e), record = async () => ({ stop: async () => sound(), cancel() {} });
  const old = new OwnTurn({ ears, lang: "ru", record, onError }), oldWords = old.stop();
  while (!made[0].sent.length) await null;
  old.cancel();
  const next = new OwnTurn({ ears, lang: "ru", record, onError }).stop();
  while (made[0].sent.length < 2) await null;
  tell({ turn: 1, text: "Старое." });
  tell({ turn: 2, text: "Новое." });
  assert.deepEqual([await oldWords, await next], ["", "Новое."]);
  const asking = new OwnTurn({ ears, lang: "ru", onError, micMs: 5, record: () => new Promise(() => {}) }), nothing = asking.stop();
  asking.cancel();
  assert.equal(await nothing, "");
  assert.deepEqual(errors, []);
});

test("the microphone's processor ends with the turn", async () => {
  let Tap;
  const sent = [];
  globalThis.AudioWorkletProcessor = class { port = { postMessage: (m) => sent.push(m) }; };
  globalThis.registerProcessor = (_, c) => { Tap = c; };
  await import("../public/listen/tap.js");
  const tap = new Tap();
  assert.equal(tap.process([[Float32Array.of(0.5)]]), true);
  tap.port.onmessage({ data: "end" });
  assert.equal(tap.process([[Float32Array.of(0.5)]]), false);
  assert.equal(sent.length, 1);
});

test("no answer in time ends the wait", async () => {
  const { ears, tell } = setUp(5);
  ears.load();
  tell({ ready: true });
  await assert.rejects(ears.words(sound(), "ru"), /in time/);
  assert.equal(ears.state, "failed");
});

test("a turn gives the recorded words, tells its errors and lets the microphone go", async () => {
  const errors = [], onError = (e) => errors.push(e), ears = { words: async (s, lang) => lang + s.length };
  const mic = { ended: 0, stop: async () => sound(), cancel() { this.ended++; } };
  assert.equal(await new OwnTurn({ ears, lang: "ru", record: async () => mic, onError }).stop(), "ru2");
  const denied = new OwnTurn({ ears, lang: "ru", onError, record: async () => { throw Object.assign(new Error("x"), { name: "NotAllowedError" }); } });
  assert.equal(await denied.stop(), "");
  assert.deepEqual(errors, ["not-allowed"]);
  let open;
  const slow = new OwnTurn({ ears, lang: "ru", onError, micMs: 5, record: () => new Promise((done) => { open = done; }) });
  assert.equal(await slow.stop(), "");
  assert.match(errors[1], /did not start/);
  open(mic);
  await slow.recording;
  assert.equal(mic.ended, 1);
  const thrown = new OwnTurn({ ears, lang: "ru", onError, record: async () => mic });
  thrown.cancel();
  await thrown.recording;
  assert.equal(await thrown.stop(), "");
  assert.equal(mic.ended, 2);
});

// The same cases as testTinyAsrRules in toy/tests/brain_tests.cpp.
test("silence around the words, then the other language", () => {
  const ask = (lang, answers) => hearWith((before, _, l) => answers[before + l] ?? "", lang);
  assert.equal(ask("ru", { "300ru": "Да." }), "Да.");
  assert.equal(ask("ru", { "150ru": "Нет." }), "Нет.");
  assert.equal(ask("en", { "500ru": "Говори по-русски." }), "Говори по-русски.");
  assert.equal(ask("en", { "500ru": "Ага." }), "");
  assert.equal(ask("ru", { "300ru": "Спик English.", "300en": "Speak English." }), "Speak English.");
  assert.equal(ask("ru", { "300ru": "Я люблю Minecraft.", "300en": "Ya lublu Minecraft." }), "Я люблю Minecraft.");
  assert.equal(ask("ru", { "300ru": "Смотрю YouTube.", "300en": "Smart through YouTube." }), "Смотрю YouTube.");
  assert.equal(ask("ru", { "300ru": "Let's play.", "300en": "Let's play!" }), "Let's play!");
  assert.equal(ask("ru", {}), "");
  assert.equal(hear({ transcribe() { throw new Error("asked about silence"); } }, new Float32Array(1600), "ru"), "");
});

const model = new URL("../public/listen/model/", import.meta.url);
test("the real model hears words in both languages and nothing in noise", { skip: !existsSync(new URL("model.1.bin", model)) && "no model: node listen-files.mjs" }, async () => {
  const { gunzipSync } = await import("node:zlib");
  const bytes = (name) => readFileSync(new URL(name, model));
  for (const name of ["model.0.bin", "model.1.bin"]) assert.ok(statSync(new URL(name, model)).size < 25 * 1024 * 1024, "Cloudflare's limit for a file");
  const tzf = gunzipSync(Buffer.concat([bytes("model.0.bin"), bytes("model.1.bin")])), vad = gunzipSync(bytes("vad.bin"));
  let seed = 7;
  const noise = Float32Array.from({ length: 16000 }, () => ((seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648 - 0.5) * 0.2);
  const clip = (name) => {
    const wav = readFileSync(new URL(`clips/${name}.wav`, import.meta.url)).subarray(44);
    return Float32Array.from({ length: wav.length / 2 }, (_, i) => wav.readInt16LE(2 * i) / 32768);
  };
  const plain = (text) => text.toLowerCase().replace(/[^a-zа-яё ]/g, "");
  for (const name of ["tinyasr.wasm", "tinyasr-relaxed.wasm"]) {
    const engine = new Engine(new WebAssembly.Module(bytes(name)), tzf, vad);
    for (const lang of ["ru", "en"]) assert.equal(hear(engine, noise, lang), "");
    assert.throws(() => engine.transcribe(noise, "fr"));
    assert.equal(plain(hear(engine, clip("da"), "ru")), "да");
    assert.equal(plain(hear(engine, clip("yes"), "en")), "yes");
    assert.match(plain(hear(engine, clip("youtube"), "ru")), /^смотрю /); // not "smart to YouTube"
  }
});
