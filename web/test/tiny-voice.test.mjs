import { test } from "node:test";
import assert from "node:assert/strict";
import { TinyVoice } from "../public/tiny-voice.js";
import { Speaker, toPcm16, toToyRate } from "../public/tts-ru/speaker.js";
import { Stress } from "../public/tts-ru/stress.js";

function setUp(waitMs) {
  const made = [];
  const voice = new TinyVoice(() => {
    const w = { sent: [], ended: false, postMessage(m) { this.sent.push(m); }, terminate() { this.ended = true; } };
    made.push(w);
    return w;
  }, () => {}, waitMs);
  return { voice, made, tell: (data) => made.at(-1).onmessage({ data }) };
}
const pcm = Int16Array.of(1, 2);

test("it says nothing until it is loaded, then answers", async () => {
  const { voice, made, tell } = setUp();
  assert.equal(await voice.say("да", "F1"), null);
  voice.load();
  voice.load();
  assert.equal(made.length, 1);
  tell({ got: 1, of: 4 });
  assert.equal(voice.percent, 25);
  assert.equal(await voice.say("да", "F1"), null);
  tell({ ready: true });
  const said = voice.say("да", "F3");
  assert.deepEqual(made[0].sent, [{ line: 1, text: "да", voice: 2 }]);
  tell({ line: 1, pcm, ms: 5 });
  assert.deepEqual(await said, { pcm, ms: 5 });
});

test("the page can wait for it to load, but not for long", async () => {
  const { voice, tell } = setUp();
  await voice.settled(); // off: at once
  voice.load();
  let done = 0;
  const all = [voice.settled(60000), voice.settled(60000)].map((p) => p.then(() => done++));
  await voice.settled(5);
  assert.deepEqual([done, voice.state], [0, "loading"]);
  tell({ ready: true });
  await Promise.all(all);
  assert.equal(done, 2);
  voice.stop();
  voice.load();
  const failed = voice.settled(60000);
  tell({ failed: "HTTP 404" });
  await failed;
});

test("a newer line ends the older one, whose answer is ignored", async () => {
  const { voice, tell } = setUp();
  voice.load();
  tell({ ready: true });
  const old = voice.say("раз", "F1"), now = voice.say("два", "F1");
  assert.equal(await old, null);
  tell({ line: 1, pcm: null, ms: 1 });
  tell({ line: 2, pcm, ms: 5 });
  assert.deepEqual(await now, { pcm, ms: 5 });
});

test("a voice that fails or hangs lets the line go, and can start again", async () => {
  const { voice, made, tell } = setUp(20);
  voice.load();
  tell({ failed: "model.onnx: HTTP 404" });
  assert.deepEqual([voice.state, voice.error, made[0].ended], ["failed", "model.onnx: HTTP 404", true]);
  voice.load();
  tell({ ready: true });
  assert.equal(await voice.say("да", "F1"), null);
  assert.deepEqual([voice.state, made[1].ended], ["failed", true]);
  voice.load();
  tell({ ready: true });
  const said = voice.say("да", "F1");
  tell({ line: voice.count, error: "one word is too long to say" });
  assert.equal(await said, null);
  assert.equal(voice.state, "ready");
  voice.stop();
  assert.deepEqual([voice.state, made[2].ended], ["off", true]);
});

test("a line is asked for sentence by sentence, unknown words of the word model", async () => {
  const words = [], runs = [];
  const speaker = new Speaker(new Stress("прив+ет\nкак дел+а".replace(" ", "\n")),
    async (ids) => { words.push(ids.length - 2); return { data: new Float32Array(ids.length * 2), width: 2 }; },
    async (ids, stress, n) => { runs.push(n); assert.equal(ids.length, stress.length); return { audio: new Float32Array(2400), frames: 9 }; });
  const out = await speaker.say("Привет, Бубо! Как дела?", 4);
  assert.deepEqual([words, runs, out.length], [[4], [4, 4], 3200]);
  assert.equal(await speaker.say("…", 0), null);
  assert.equal(await speaker.say("Привет", 0, () => true), null);
});

test("what the voice makes too long is said in parts", async () => {
  let runs = 0;
  const speaker = new Speaker(new Stress("прив+ет"), null, async () => ({ audio: new Float32Array(240), frames: ++runs === 1 ? 5000 : 9 }));
  assert.equal((await speaker.say("Привет, привет", 0)).length, 320);
  assert.equal(runs, 3);
});

test("24 to 16 kHz keeps a voice's tones and drops what 16 kHz cannot hold", () => {
  const tone = (hz) => Float32Array.from({ length: 4800 }, (_, i) => Math.sin((2 * Math.PI * hz * i) / 24000));
  const wrong = (hz) => { // against the same tone made at 16 kHz
    const y = toToyRate(tone(hz));
    return Math.max(...y.slice(100, -100).map((v, i) => Math.abs(v - Math.sin((2 * Math.PI * hz * (i + 100)) / 16000))));
  };
  assert.ok(wrong(440) < 0.01 && wrong(5000) < 0.01, `${wrong(440)} ${wrong(5000)}`);
  assert.ok(Math.max(...toToyRate(tone(10000)).slice(100, -100).map(Math.abs)) < 0.01);
  assert.deepEqual([...toPcm16(Float32Array.of(0, 2, -1))], [0, 32439, -16220]);
});
