import assert from "node:assert/strict";
import { test } from "node:test";
import * as W from "../dist/hint-words.js";
import { hintLang, hintWords, joinHints, withChoices } from "../dist/hint.js";
import { perfTables, perfReports } from "../dist/perf.js";

test("hints follow the device's language until one is chosen", () => {
  assert.equal(hintLang(null, "ru-RU"), "ru");
  assert.equal(hintLang("auto", "en-US"), "en");
  assert.equal(hintLang("ru", "en-US"), "ru");
  assert.equal(hintLang("en", "ru"), "en");
  assert.equal(hintLang(null, "run"), "en");
});

test("a hint without Russian is shown in English", () => {
  assert.equal(hintWords("Only this.", "ru"), "Only this.");
  assert.equal(hintWords({ en: "a", ru: "" }, "ru"), "a");
  assert.equal(joinHints(undefined, null, false), undefined);
  assert.deepEqual(joinHints("a", { en: "b", ru: "б" }), { en: "a\nb", ru: "a\nб" });
});

test("a list's hint names what its choices mean, and only those with words", () => {
  const options = [{ label: "Fast", hint: { en: "rough.", ru: "грубо." } }, { label: "Plain" }];
  assert.deepEqual(withChoices({ en: "How.", ru: "Как." }, options), { en: "How.\nFast: rough.", ru: "Как.\nFast: грубо." });
  assert.equal(withChoices(undefined, [{ label: "Plain" }]), undefined);
});

test("every hint of the interface is in both languages, and short", () => {
  for (const group of ["UI", "MARK", "LAB", "MEASURES", "PERF"]) for (const [name, { en, ru }] of Object.entries(W[group])) {
    assert.ok(en && !/[а-яё]/i.test(en), `${group}.${name} en`);
    assert.match(ru, /[а-яё]/i, `${group}.${name} ru`);
    for (const text of [en, ru]) assert.ok(text.length <= 230, `${group}.${name}: ${text.length} characters`);
  }
});

test("every column of the performance report says what it means", () => {
  const at = "2026-12-23T10:00:00Z", run = "desktop-1";
  const tables = perfTables(perfReports([{ t: "run", at, run, readyMs: 900 }, { t: "use", at, run, seconds: 30, cpu: 20, computer: 30, memory: 100, gap: 40, pictures: 30 },
    { t: "turn", at, run, hear: 100, think: 500, make: 200, total: 900 }, { t: "call", at, run, provider: "a", model: "m", ms: 500 }])[0]);
  assert.equal(tables.length, 6);
  for (const t of tables) {
    t.head.forEach((name, i) => assert.equal(!!t.headHints[i], !!name, `${t.title}: ${name}`));
    if (t.rowHints) assert.equal(t.rowHints.length, t.rows.length);
  }
});
