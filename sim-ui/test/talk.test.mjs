import assert from "node:assert/strict";
import { test } from "node:test";
import { TalkController } from "../dist/talk.js";

function rig(timing = {}, end = () => {}) {
  const calls = [], clock = { now: 1000 };
  const talk = new TalkController({ begin: () => calls.push("begin"), end: () => { calls.push("end"); return end(); }, cancel: () => calls.push("cancel") }, timing, () => {}, () => clock.now);
  const pass = (ms) => { for (let i = 0; i < ms; i += 50) { clock.now += 50; talk.tick(); } };
  return { talk, calls, pass, settle: () => new Promise((r) => setImmediate(r)) };
}

test("hold, let go: the turn is sent a moment after the release, not at once", async () => {
  const { talk, calls, pass, settle } = rig();
  talk.press(); pass(1500); talk.release();
  pass(400); await settle();
  assert.deepEqual(calls, ["begin"]);
  assert.equal(talk.phase, "finishing");
  pass(400); await settle();
  assert.deepEqual(calls, ["begin", "end"]);
  assert.equal(talk.phase, "idle");
});

test("words that still arrive keep it listening, up to the limit", async () => {
  const { talk, calls, pass, settle } = rig();
  talk.press(); pass(1000); talk.release();
  pass(500); talk.heard(); pass(700); await settle();
  assert.deepEqual(calls, ["begin"]);
  pass(300); await settle();
  assert.deepEqual(calls, ["begin", "end"]);

  const noisy = rig();
  noisy.talk.press(); noisy.pass(1000); noisy.talk.release();
  for (let i = 0; i < 29; i++) { noisy.pass(100); noisy.talk.heard(); }
  await noisy.settle();
  assert.deepEqual(noisy.calls, ["begin"]);
  noisy.pass(200); await noisy.settle();
  assert.deepEqual(noisy.calls, ["begin", "end"]);
});

test("a tap starts, the next tap stops", async () => {
  const { talk, calls, pass, settle } = rig();
  talk.press(); pass(100); talk.release();
  assert.equal(talk.phase, "latched");
  pass(5000);
  assert.deepEqual(calls, ["begin"]);
  talk.press(); talk.release(); pass(900); await settle();
  assert.deepEqual(calls, ["begin", "end"]);
});

test("a touch the system takes away goes on listening", async () => {
  const { talk, calls, pass } = rig();
  talk.press(); pass(1000); talk.lost();
  assert.equal(talk.phase, "latched");
  pass(3000);
  assert.deepEqual(calls, ["begin"]);
});

test("pressing again before the turn is sent carries on with the same turn", async () => {
  const { talk, calls, pass, settle } = rig();
  talk.press(); pass(1000); talk.release(); pass(300);
  talk.press(); pass(100); talk.release(); pass(900); await settle();
  assert.deepEqual(calls, ["begin", "end"]);
});

test("stop throws the turn away, also while it is being sent", async () => {
  const a = rig();
  a.talk.press(); a.pass(1000); a.talk.abort(); a.talk.release();
  assert.deepEqual(a.calls, ["begin", "cancel"]);
  assert.equal(a.talk.phase, "idle");

  let finish;
  const b = rig({}, () => new Promise((r) => { finish = r; }));
  b.talk.press(); b.pass(1000); b.talk.release(); b.pass(1000); await b.settle();
  assert.equal(b.talk.phase, "closing");
  b.talk.abort();
  b.talk.press(); // a new turn: the old one's answer must not end it
  finish(); await b.settle();
  assert.equal(b.talk.phase, "holding");
  assert.deepEqual(b.calls, ["begin", "end", "cancel", "begin"]);
});

test("pressing while the last turn is sent starts the next one when it is done", async () => {
  let finish;
  const { talk, calls, pass, settle } = rig({}, () => new Promise((r) => { finish = r; }));
  talk.press(); pass(1000); talk.release(); pass(1000); await settle();
  talk.press();
  assert.deepEqual(calls, ["begin", "end"]);
  finish(); await settle();
  assert.deepEqual(calls, ["begin", "end", "begin"]);
});

test("a forgotten turn ends by itself", async () => {
  const { talk, calls, pass, settle } = rig({ maxMs: 5000 });
  talk.press(); pass(100); talk.release(); pass(5000); await settle();
  assert.deepEqual(calls, ["begin", "end"]);
});
