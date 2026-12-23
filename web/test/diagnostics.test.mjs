import { test } from "node:test";
import assert from "node:assert/strict";
import "../public/diagnostics.js";
import { saveComment } from "../src/worker.ts";
const D = globalThis.ToyDiagnostics;

const trail = Array.from({ length: 300 }, (_, i) => ({ t: String(i), who: i % 2 ? "child" : "toy", text: "line " + i, id: i % 2 ? undefined : i / 2 + 1 }));

test("the log keeps what surrounds an old line and the last lines", () => {
  const s = D.sectionOf(trail, 51); // index 100
  assert.equal(s[0].t, "70");
  assert.ok(s.some((e) => e.t === "110") && !s.some((e) => e.t === "111"));
  assert.equal(s.at(-1).t, "299");
  assert.equal(s.length, 41 + 60);
  assert.equal(D.sectionOf(trail, 0).length, 60);
});

test("too long a log drops far lines first, never the line itself", () => {
  const s = D.sectionOf(trail, 51, 1500);
  assert.ok(JSON.stringify(s).length <= 1500);
  assert.ok(s.some((e) => e.id === 51));
  assert.ok(D.sectionOf(trail, 51, 60).some((e) => e.id === 51));
});

test("the light tells ready, fallback and silent apart", () => {
  const p = (name, state, more = {}) => ({ name, state, calls: 0, failures: 0, lastMs: 0, restMs: 0, why: "", ...more });
  assert.deepEqual(D.llmLight({ state: "online", providers: [p("groq", "ready", { lastMs: 640 })] }), { level: "ok", text: "LLM: groq · 0.6 s" });
  assert.equal(D.llmLight({ state: "limited", providers: [p("groq", "resting"), p("gemini", "ready")] }).level, "warn");
  assert.equal(D.llmLight({ state: "offline", providers: [p("groq", "resting")] }).level, "bad");
  assert.equal(D.llmLight({ state: "none", providers: [] }).level, "bad");
  assert.match(D.describeProvider(p("groq", "resting", { why: "is rate-limited", restMs: 45000, calls: 3, failures: 1 })), /is rate-limited, next try in 45 s; 3 calls, 1 failed/);
});

test("the counter counts characters, not code units", () => {
  assert.equal(D.counter("щ🐘", 500).n, 2);
  assert.equal(D.counter("a".repeat(501), 500).level, "over");
  assert.equal(D.counter("a".repeat(450), 500).level, "near");
});

test("the server keeps a full note and the whole context", async () => {
  let bound;
  const env = { DB: { prepare: () => ({ bind: (...v) => { bound = v; return { first: async () => ({ id: 7 }) }; } }) } };
  const state = { profile: { memories: Array.from({ length: 60 }, () => ({ text: "м".repeat(200) })) }, turns: [] };
  const window = "data:image/jpeg;base64,/9j/4AAQ";
  const body = { screenshotWindow: window, kind: "mark", category: "other", text: "н".repeat(500), better: "л".repeat(500), line: "x", state, log: trail, llm: { prompts: { a: "p".repeat(20000) }, calls: [] } };
  const r = await saveComment(env, "r", new Request("https://x/api/comments", { method: "POST", body: JSON.stringify(body) }));
  assert.equal(r.status, 200);
  assert.equal(bound[4].length, 500);
  assert.equal(bound[5].length, 500);
  assert.deepEqual(JSON.parse(bound[9]), JSON.parse(JSON.stringify(state)));
  assert.equal(JSON.parse(bound[10]).length, 300);
  assert.equal(JSON.parse(bound[11]).prompts.a.length, 20000);
  assert.equal(bound[14], window);
});
