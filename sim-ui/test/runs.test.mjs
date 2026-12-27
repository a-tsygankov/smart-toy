import assert from "node:assert/strict";
import { test } from "node:test";
import { batches, byConversation, columns, comparable, conversations, isRecord, later, overview, ownScenario, passed, readStories, sideBySide, storyDays, storyFile, storyProblem } from "../dist/runs.js";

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
  const [row] = byConversation(cols);
  assert.deepEqual(row.cells[0].map((r) => r.attempt), [1, 2]);
});

test("only runs of the same conversation are compared; an edited one is another", () => {
  const talk = (id, version, title = id.toUpperCase()) => ({ id, title, lang: "ru", version });
  const both = [head({ scenario: talk("s", "v1") }), head({ id: "2-0", batch: "2", llm: b, scenario: talk("s", "v1") })];
  const more = [...both, head({ id: "1-1", passed: 4, scenario: talk("x", "v7") }), head({ id: "2-1", batch: "2", at: "u", llm: b, scenario: talk("s", "v2") })];
  const { cols, left } = comparable(columns(more));
  assert.deepEqual(cols.map((c) => c.runs.map((r) => r.id)), [["1-0"], ["2-0"]]);
  assert.deepEqual(left, ["X", "S"]);
  assert.equal(overview(cols)[0].text[0], "50% (2 of 4)"); // without the run of X
  assert.deepEqual(comparable(columns([head()])).left, []);
  assert.deepEqual(conversations(more), [{ key: "v1", title: "S", edited: "t" }, { key: "v2", title: "S", edited: "u" }, { key: "v7", title: "X", edited: "" }]);
  // The same text under another id, as in one's own conversation written in both simulators.
  assert.equal(byConversation(columns([head(), head({ id: "2-0", batch: "2", scenario: talk("own-1", "v1") })])).length, 1);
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

test("a story: its days, the time between talks and what it did to the memory", () => {
  assert.equal(storyDays({ turns: [{ child: "a", at: "2026-12-14T07:40" }, { child: "b" }, { child: "c", at: "2026-12-20T18:00" }] }), 7);
  assert.equal(storyDays({ turns: [{ child: "a" }] }), 0);
  assert.deepEqual([later(40), later(600), later(4 * 1440)], ["40 min later", "10 h later", "4 days later"]);
  const wake = { away: 600, on: false, toy: "Hi", game: "riddles", gameKept: false, talk: 4, talkKept: 4, over: ["was ill"], linesDropped: 0, facts: 1 };
  assert.deepEqual(passed(wake), ["The game (riddles) is forgotten", "The last talk is still in mind", "Over now: was ill", "1 fact kept"]);
  assert.equal(sideBySide([record({ ...turn("Hi"), at: "2026-12-14T07:40", wakes: wake })])[0].at, "2026-12-14T07:40");
});

test("answers off the story are counted, and mended runs are a column of their own", () => {
  const cols = columns([head({ off: 3, offStory: "mark" }), head({ id: "1-1", off: 1, mended: 1, offStory: "written" })]);
  assert.equal(cols.length, 2);
  assert.deepEqual(overview(cols).find((r) => r.label === "Off the story").text, ["3", "1"]);
  assert.equal(overview(columns([head()])).some((r) => r.label === "Off the story"), false);
  assert.equal(columns([head(), head({ id: "1-1", offStory: "mark" })]).length, 1); // runs from before stories
});

const story = (...turns) => ({ id: "trip", title: "A trip", lang: "en", turns });

test("a story goes to a file and back, without its place in the list", () => {
  const s = { ...story({ child: "hi", at: "2026-12-14T07:40" }, { silence: true }), profile: { child: "Emma" } };
  assert.deepEqual(readStories("\uFEFF" + storyFile({ ...s, group: "own" })), [s]);
  assert.throws(() => readStories("hello"), /not a story file/);
  assert.throws(() => readStories("null"), /no story/);
  assert.throws(() => readStories(JSON.stringify({ format: "smart-toy-story", version: 2, scenarios: [s] })), /newer version/);
  assert.throws(() => readStories(JSON.stringify({ scenarios: [s, null] })), /“Story 2”: it is not a conversation/);
});

test("what is wrong with a story is said, with its line", () => {
  const at = "2026-12-14T07:40";
  for (const [turns, why] of [
    [[], /no lines/], [[{ note: "x" }], /line 1 says nothing/], [[{ child: "a" }, { child: "b", at }], /line 1 has no time/],
    [[{ child: "a", at: "2026-02-30T07:40" }], /cannot be read/], [[{ child: "a", at: "14 December" }], /cannot be read/],
    [[{ child: "a", at }, { child: "b", at: "2026-12-13T07:40" }], /line 2 is earlier/],
    [[{ child: "a", at }, { child: "b" }, { child: "c", at }], /line 3 is earlier/], // line 2 is a minute later
    [[{ child: "a", must: { remember: "cat" } }], /unknown: remember/], [[{ child: "a", expect: "cat" }], /not a list/],
    [[{ child: "a", right: { intent: "chat" } }], /says nothing/], [Array(61).fill({ child: "a" }), /more than 60/],
  ]) assert.match(storyProblem(story(...turns)), why);
  assert.match(storyProblem({ ...story({ child: "a" }), lang: "de" }), /language/);
  assert.match(storyProblem({ ...story({ child: "a" }), id: "../a" }), /id/);
  assert.equal(storyProblem(story(...Array(61).fill({ child: "a" }).map((t, i) => (i ? t : { ...t, at })))), "");
});
