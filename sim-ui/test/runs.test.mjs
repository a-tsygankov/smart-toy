import assert from "node:assert/strict";
import { test } from "node:test";
import { batches, byScenario, columns, isRecord, overview, ownScenario, sideBySide } from "../dist/runs.js";

const head = (o = {}) => ({
  id: "1-0", at: "t", batch: "1", origin: "web", build: "", scenario: { id: "s", title: "S", lang: "ru", version: "v1" },
  llm: { id: "a/x", provider: "a", model: "x", used: "" }, everyTurn: false, patient: false, attempt: 1, stopped: "", turns: 2,
  checks: 4, passed: 2, asked: 2, answered: 2, dropped: 0, medianMs: 500, slowestMs: 900, promptTokens: 100, completionTokens: 20, ms: 1, ...o,
});
const b = { id: "b/y", provider: "b", model: "y", used: "" };
const turn = (toy, ok = true) => ({ n: 1, child: "hi", silence: false, note: "", toy, source: "script", llm: "off", llmMs: -1, waitedMs: 0, problem: "", understood: null, checks: [{ what: "x", ok }], calls: [] });
const record = (...turns) => ({ format: 1, head: head(), scenario: { id: "s", title: "S", lang: "ru", turns: [{ child: "hi" }, { child: "bye" }] }, opening: "", turns, prompts: {}, profile: {} });

test("runs started together are one batch, the newest first", () => {
  const list = batches([head(), head({ id: "1-1", llm: b }), head({ id: "2-0", batch: "2" })]);
  assert.deepEqual(list.map((x) => [x.id, x.runs.length, x.models.length]), [["2", 1, 1], ["1", 2, 2]]);
  assert.equal(list[1].checks, 8);
});

test("a column is a model with its settings; repeats are in one column, in order", () => {
  const cols = columns([head({ id: "1-10", attempt: 2 }), head(), head({ id: "1-1", llm: b }), head({ id: "1-3", everyTurn: true })]);
  assert.deepEqual(cols.map((c) => c.runs.length), [2, 1, 1]);
  const [row] = byScenario(cols);
  assert.deepEqual(row.cells[0].map((r) => r.attempt), [1, 2]);
  assert.equal(row.versions, 1);
  assert.equal(byScenario(columns([head(), head({ id: "2", batch: "2", scenario: { id: "s", title: "S", lang: "ru", version: "v2" } })]))[0].versions, 2);
});

test("the best is marked only where there is a difference", () => {
  const rows = overview(columns([head(), head({ id: "1-1", llm: b, passed: 3, medianMs: 700 }), head({ id: "1-2", llm: { ...b, id: "script" }, asked: 0, answered: 0, medianMs: -1, slowestMs: -1 })]));
  const row = (label) => rows.find((r) => r.label === label);
  assert.deepEqual(row("Expectations met").best, [1]);
  assert.equal(row("Expectations met").text[1], "75% (3 of 4)");
  assert.deepEqual(row("Usual answer time").best, [0]);
  assert.equal(row("Usual answer time").text[2], "–");
  assert.deepEqual(row("Model answered").best, []);
});

test("the same line side by side, also when a run was cut short", () => {
  const rows = sideBySide([record(turn("Hello!"), turn("Bye")), record(turn("hello")), null]);
  assert.equal(rows.length, 2);
  assert.equal(rows[0].differs, true); // the run that is gone
  assert.equal(sideBySide([record(turn("Hello!")), record(turn("hello"))])[0].differs, false);
  assert.equal(sideBySide([record(turn("Hello")), record(turn("Hello", false))])[0].differs, true);
  assert.equal(rows[1].child, "bye");
});

test("a conversation of one's own", () => {
  const s = ownScenario("own-1", "", "ru", "привет\n\n (тишина) \nпока");
  assert.deepEqual(s.turns, [{ child: "привет" }, { silence: true }, { child: "пока" }]);
  assert.equal(s.title, "привет");
  assert.equal(ownScenario("x", "t", "ru", " \n(silence)"), null);
});

test("only a record is taken for one", () => {
  assert.equal(isRecord(record()), true);
  for (const bad of [null, {}, { ...record(), format: 2 }, { ...record(), head: head({ id: "../a" }) }]) assert.equal(isRecord(bad), false);
});
