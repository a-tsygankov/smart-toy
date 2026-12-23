import assert from "node:assert/strict";
import { test } from "node:test";
import { parsePerf, percentile, perfReports, perfTables, perfText } from "../dist/perf.js";

const at = (min) => new Date(Date.UTC(2026, 11, 23, 10, min)).toISOString();
const run = "desktop-1";
const use = (min, o) => ({ t: "use", at: at(min), run, seconds: 30, cpu: 40, memory: 200, ...o });
const turn = (min, total, o) => ({ t: "turn", at: at(min), run, total, ...o });
const call = (min, ms, o) => ({ t: "call", at: at(min), run, provider: "groq", model: "m", for: "turn", ms, out: 1024, in: 1024, promptTokens: 100, answerTokens: 10, ...o });

test("percentile takes a value of the list", () => {
  assert.equal(percentile([5, 1, 3], 0.5), 3);
  assert.equal(percentile([1, 2, 3, 4, 5, 6, 7, 8, 9, 10], 0.9), 9);
  assert.equal(percentile([], 0.5), 0);
});

test("a log with broken and foreign lines keeps the good ones", () => {
  assert.equal(parsePerf(JSON.stringify(use(0)) + '\n{"t":"use","cp\n\n[1]\nnull\n{"t":"other","at":"x","run":"y"}\n').length, 1);
});

test("load is weighed by time, and standard figures come out", () => {
  const [r] = perfReports([{ t: "run", at: at(0), run, build: "abc", system: "Linux", cores: 4, readyMs: 900 }, use(1, { seconds: 5, cpu: 100 }), use(2, { seconds: 15, cpu: 20, peak: 300 })]);
  assert.equal(r.cpu.mean, 40);
  assert.equal(r.cpu.max, 100);
  assert.equal(r.memory.max, 300);
  assert.equal(r.memory.growth, null); // too short
  assert.equal(r.runs, 1);
  assert.deepEqual(r.watch, []);
});

test("models: failures by reason, times of the answers a child waited for", () => {
  const [r] = perfReports([call(1, 500), call(2, 700), call(3, 9000, { for: "ahead" }), call(4, 4500, { failed: "too slow", promptTokens: undefined, answerTokens: undefined })]);
  const m = r.models[0];
  assert.deepEqual([m.id, m.calls, m.ahead, m.failed, m.reasons], ["groq/m", 4, 1, 1, [["too slow", 1]]]);
  assert.deepEqual([m.time.n, m.time.max, m.promptTokens, m.answerTokens, m.kb], [2, 700, 300, 30, 8]);
});

test("typed words do not make hearing look fast", () => {
  const [r] = perfReports([turn(1, 100, { hear: 0 }), turn(2, 900, { hear: 400 })]);
  assert.deepEqual([r.turns.hear.n, r.turns.hear.median, r.turns.n], [1, 400, 2]);
  assert.equal(r.slowest[0].total, 900);
});

test("what stands out: slow answers, failing models, a held-up loop, growing memory", () => {
  const rows = [turn(1, 3000), ...Array.from({ length: 10 }, (_, i) => call(i, 500, i < 3 ? { failed: "rate limit" } : {})),
    ...Array.from({ length: 120 }, (_, i) => use(i, { memory: 200 + i, gap: i === 50 ? 2500 : 5 }))];
  const text = perfReports(rows)[0].watch.join("\n");
  assert.match(text, /longer than 3\.0 s/);
  assert.match(text, /groq\/m failed 3 of 10 times \(rate limit 3\)/);
  assert.match(text, /stood still for up to 2\.5 s/);
  assert.match(text, /Memory grew by about \d+ MB an hour/);
});

test("desktop and web apart; an older start only names the version", () => {
  const rows = [{ t: "run", at: at(0), run, build: "old1", cores: 8, readyMs: 5 }, use(30), { ...use(31), run: "web-1", cpu: undefined, busy: 12 }];
  const [d, w] = perfReports(rows, at(10));
  assert.deepEqual([d.origin, w.origin, d.builds[0].key, d.cores, d.ready], ["desktop", "web", "old1", 8, null]);
  assert.equal(w.cpu, null);
  assert.equal(w.busy.mean, 12);
  assert.equal(w.days[0].load, 12);
});

test("the text has every table, and an empty log says so", () => {
  const reports = perfReports([use(0), turn(1, 100), call(1, 90, { model: "a|b" })]);
  const text = perfText(reports);
  for (const t of perfTables(reports[0])) assert.ok(text.includes("### " + t.title));
  assert.ok(text.includes("groq/a\\|b"));
  assert.match(perfText(perfReports([])), /Nothing measured/);
});
