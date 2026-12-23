import assert from "node:assert/strict";
import { test } from "node:test";
import { SpeechTurn, joinResults } from "../dist/speech.js";

const tick = (ms = 5) => new Promise((r) => setTimeout(r, ms));
function rig(o = {}) {
  const made = [], words = [], errors = [];
  const create = () => {
    const rec = { start() {}, stop() { this.stopped = true; }, abort() { this.aborted = true; } };
    rec.says = (...parts) => rec.onresult?.({ results: parts.map((p) => ({ 0: { transcript: p, confidence: 0.9 }, length: 1, isFinal: false })) });
    made.push(rec);
    return rec;
  };
  const turn = new SpeechTurn({ create, lang: "ru-RU", onWords: (w) => words.push(w), onError: (e) => errors.push(e), lastWordsMs: 60, ...o });
  return { turn, made, words, errors };
}

test("joins results; a result that repeats everything so far replaces it", () => {
  assert.equal(joinResults(["расскажи ", " сказку"]), "расскажи сказку");
  assert.equal(joinResults(["Расскажи", "расскажи сказку", "расскажи сказку про кота"]), "расскажи сказку про кота");
  assert.equal(joinResults(["", "  "]), "");
});

test("a recognition the browser ends early is started again and nothing is lost", async () => {
  const { turn, made } = rig();
  made[0].says("меня зовут");
  made[0].onend();
  await tick();
  assert.equal(made.length, 2);
  made[1].says("Маша");
  const p = turn.stop();
  made[1].onend();
  assert.equal(await p, "меня зовут Маша");
  assert.equal(turn.restarts, 1);
});

test("words that come after stopping still count", async () => {
  const { turn, made } = rig();
  made[0].says("хочу");
  const p = turn.stop();
  assert.ok(made[0].stopped);
  made[0].says("хочу песню");
  made[0].onend();
  assert.equal(await p, "хочу песню");
});

test("a browser that never ends does not hold the turn", async () => {
  const { turn, made } = rig();
  made[0].says("привет");
  assert.equal(await turn.stop(), "привет");
  assert.ok(made[0].aborted);
});

test("no permission: says so once and does not try forever", async () => {
  const { turn, made, errors } = rig();
  made[0].onerror({ error: "not-allowed" });
  made[0].onend();
  await tick();
  assert.equal(made.length, 1);
  assert.deepEqual(errors, ["not-allowed"]);
  assert.equal(await turn.stop(), "");
});

test("a cancelled turn makes no more recognitions", async () => {
  const { turn, made } = rig();
  turn.cancel();
  assert.ok(made[0].aborted);
  await tick();
  assert.equal(made.length, 1);
});
