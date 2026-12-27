import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import {
  ABOUT_FIELDS, addAvoid, bandFor, COLOURS, currentAge, factPrint, parseFeedback, parseProfile, serializeFeedback, serializeProfile, validBirthday,
} from "../public/parent/model.js";
import { applyOps, forgottenTexts, markKey, memoryKey, opsTouch, removals, setOp } from "../public/parent/ops.js";

// What toy/brain/src/profile.cpp writes (format version 2 plus the parent keys).
const PROFILE = `version=2
lang=ru
child_name=Маша
toy_name=Пушок
age=5
age_set=2026-12-14
band=
colour=blue
animal=котики
introduced=1
birthday=
avoid=смерть
memory=2026-12-14|pets|Есть собака Рекс
memory=2026-12-15|concern|мне страшно
`;
const FEEDBACK = `version=1
note=2026-12-14|Маша|too_hard|ru|3-4|1|llm:groq/x|Фотосинтез помогает растениям расти.|слишком сложно|Цветочкам нужно солнышко.
note=2026-12-15||scary|ru|3-4|1|joke.ru.3|Страшная шутка||
`;

test("profile round trip keeps the brain's text byte for byte", () => {
  assert.equal(serializeProfile(parseProfile(PROFILE)), PROFILE);
  const p = parseProfile(PROFILE);
  assert.equal(p.fields.child_name, "Маша");
  assert.deepEqual(p.avoid, ["смерть"]);
  assert.equal(p.memories.length, 2);
  assert.equal(p.memories[1].topic, "concern");
});

test("unknown profile keys from a newer toy are kept", () => {
  const text = PROFILE + "future_key=1\n";
  assert.match(serializeProfile(parseProfile(text)), /future_key=1\n$/);
});

test("an empty toy gets a profile the brain can read", () => {
  const p = parseProfile("");
  p.fields.birthday = "2020-03-01";
  const out = serializeProfile(p);
  assert.match(out, /^version=2\nlang=ru\n/);
  assert.match(out, /\nage=0\n/);
  assert.match(out, /\nbirthday=2020-03-01\n/);
});

test("feedback round trip and cleaning of separators", () => {
  assert.equal(serializeFeedback(parseFeedback(FEEDBACK)), FEEDBACK);
  const b = parseFeedback(FEEDBACK);
  b.notes[0].note = "a|b\nc";
  assert.match(serializeFeedback(b), /\|a b c\|/);
});

test("age and band follow the birthday like toy/brain/src/age.cpp", () => {
  const f = parseProfile(PROFILE).fields;
  assert.equal(currentAge(f, "2026-12-20"), 5);
  assert.equal(currentAge(f, "2027-12-14"), 6);
  assert.equal(currentAge({ ...f, birthday: "2020-03-01" }, "2026-12-20"), 6);
  assert.equal(currentAge({ ...f, birthday: "2026-01-01" }, "2026-12-20"), 5); // under 1: ignored
  assert.equal(bandFor({ ...f, birthday: "2024-01-01" }, "2026-12-20"), "2");
  assert.equal(bandFor({ ...f, band: "9-10+" }, "2026-12-20"), "9-10");
  assert.equal(bandFor({ age: "0" }, "2026-12-20"), "3-4");
  assert.ok(validBirthday("", "2026-12-20"));
  assert.ok(validBirthday("2020-03-01", "2026-12-20"));
  assert.ok(!validBirthday("2026-06-01", "2026-12-20"));
  assert.ok(!validBirthday("2000-01-01", "2026-12-20"));
});

test("topics to avoid: trimmed, no duplicates, at most 20", () => {
  let l = addAvoid([], "  monsters\n");
  assert.deepEqual(l, ["monsters"]);
  assert.equal(addAvoid(l, "Monsters"), l);
  for (let i = 0; i < 30; i++) l = addAvoid(l, "t" + i);
  assert.equal(l.length, 20);
});

test("edits replay on the toy's newer version without losing what it learned", () => {
  const p = parseProfile(PROFILE), f = parseFeedback(FEEDBACK);
  let ops = [];
  ops = setOp(ops, { t: "field", k: "birthday", v: "2020-03-01" });
  ops = setOp(ops, { t: "field", k: "birthday", v: "2020-03-02" });
  ops = setOp(ops, { t: "avoidAdd", v: "monsters" });
  ops = setOp(ops, { t: "forget", key: memoryKey(p.memories[0]) });
  ops = setOp(ops, { t: "markActive", key: markKey(f.notes[1]), v: false });
  ops = setOp(ops, { t: "field", k: "introduced", v: "0" }); // not a grown-up field: ignored
  assert.equal(ops.length, 4);
  assert.ok(opsTouch(ops, "brain.profile") && opsTouch(ops, "brain.feedback"));

  // Meanwhile the toy learned something new.
  const newer = parseProfile(PROFILE + "memory=2026-12-20|likes|Любит рисовать\n");
  const v = applyOps(ops, { profile: newer, feedback: f });
  assert.equal(v.profile.fields.birthday, "2020-03-02");
  assert.equal(v.profile.fields.introduced, "1");
  assert.deepEqual(v.profile.avoid, ["смерть", "monsters"]);
  assert.deepEqual(v.profile.memories.map((m) => m.text), ["мне страшно", "Любит рисовать"]);
  assert.equal(v.feedback.notes[1].active, false);
  // The inputs are not changed.
  assert.equal(newer.memories.length, 3);
  assert.equal(f.notes[1].active, true);
});

test("adding then removing a topic cancels out; deleting a mark drops its switch", () => {
  let ops = setOp([], { t: "avoidAdd", v: "x" });
  ops = setOp(ops, { t: "avoidRemove", v: "x" });
  assert.deepEqual(ops, []);
  ops = setOp([], { t: "markActive", key: "k", v: false });
  ops = setOp(ops, { t: "markDelete", key: "k" });
  assert.deepEqual(ops, [{ t: "markDelete", key: "k" }]);
  assert.ok(!opsTouch(ops, "brain.profile"));
});

test("an age a grown-up types counts from today", () => {
  const v = applyOps([{ t: "field", k: "age", v: "6" }], { profile: parseProfile(PROFILE), feedback: parseFeedback("") });
  assert.equal(v.profile.fields.age, "6");
  assert.match(v.profile.fields.age_set, /^\d{4}-\d{2}-\d{2}$/);
});

// As the brain writes it since ADR 0017.
const FULL = PROFILE.replace(/memory=[^]*$/, "") + `locked=age
about=fav_food|2026-12-20|0|пицца
about=pets|2026-12-20|1|собака Рекс
about=pets|2026-12-21|0|кот | Мурзик
played=riddle|4|2026-12-21
memory=2026-12-14|pets|Есть собака | Рекс
kept=2026-12-14|family|Есть брат Петя.
was=2026-12-14|pets|Рекс живёт дома.
imagined=dream|2026-12-20|other|Летала на Луну.
imagined=pretend+|2026-12-20|other|Живёт в замке.
memory=2026-12-15|concern|мне страшно
forgot=2dc43819faad13de
`;

test("the profile of ADR 0017 round trips byte for byte", () => {
  const p = parseProfile(FULL);
  assert.equal(serializeProfile(p), FULL);
  assert.deepEqual(p.memories.map((m) => [m.world, m.kept, m.past]), [
    ["real", false, false], ["real", true, false], ["real", false, true], ["dream", false, false], ["pretend", true, false], ["real", false, false]]);
  assert.equal(p.about[2].text, "кот | Мурзик");
  // Lines of a newer toy: an unknown field stays, an unknown world is not real.
  const newer = parseProfile("about=shoe_size|1|0|28\nimagined=film|1|pets|A robot.\n");
  assert.match(serializeProfile(newer), /^about=shoe_size\|1\|0\|28$/m);
  assert.equal(newer.memories[0].world, "unsure");
});

test("the fields are the brain's", async () => {
  const { readFileSync } = await import("node:fs");
  const cpp = readFileSync(new URL("../../toy/brain/src/profile.cpp", import.meta.url), "utf8");
  const table = cpp.slice(cpp.indexOf("aboutFields() {"), cpp.indexOf("findAboutField(const"));
  const rows = [...table.matchAll(/\{"(\w+)", "[^"]+", (true|false), (?:true|false)\}/g)].map((m) => [m[1], m[2] === "true"]);
  assert.deepEqual(ABOUT_FIELDS.map((f) => [f.id, f.list]), rows);
});

test("a deleted fact leaves the same number as in the brain", () => {
  // The same table as testFactPrint() in toy/tests/memory_tests.cpp.
  const table = {
    "Папа потерял работу.": "2dc43819faad13de", "Has a dog called Rex.": "a7b16c2b66d06027", "Ёжик живёт в саду": "a41b793d221135da",
    "It's Mia's 5th birthday": "e1b88e2161dbab15", "Да": "4c40b113d2054c7f",
  };
  for (const [text, print] of Object.entries(table)) assert.equal(factPrint(text), print, text);
});

test("forget, keep and the world of a memory", () => {
  const p = parseProfile(FULL), feedback = parseFeedback("");
  const key = (i) => memoryKey(p.memories[i]);
  let ops = [];
  ops = setOp(ops, { t: "forget", key: key(0) });
  ops = setOp(ops, { t: "forget", key: key(5) });
  ops = setOp(ops, { t: "keep", key: key(2), v: true });
  ops = setOp(ops, { t: "world", key: key(1), v: "story" });
  ops = setOp(ops, { t: "world", key: key(1), v: "pretend" });
  ops = setOp(ops, { t: "keep", key: key(4), v: false });
  assert.equal(ops.length, 5);
  assert.ok(opsTouch(ops, "brain.profile") && !opsTouch(ops, "brain.feedback"));
  const out = applyOps(ops, { profile: p, feedback }).profile;
  assert.deepEqual(out.memories.map((m) => [m.text, m.world, m.kept, m.past]), [
    ["Есть брат Петя.", "pretend", true, false], ["Рекс живёт дома.", "real", true, false],
    ["Летала на Луну.", "dream", false, false], ["Живёт в замке.", "pretend", false, false]]);
  // The fact is not learned again; a worry always is.
  assert.deepEqual(out.forgotten, ["2dc43819faad13de", factPrint("Есть собака | Рекс")]);
  assert.equal(p.memories[1].world, "real", "the server's version is not touched");
});

test("a grown-up fills the fields: theirs stay, deleted ones are not learned again", () => {
  const p = parseProfile(FULL), feedback = parseFeedback("");
  let ops = setOp([], { t: "about", k: "fav_food", v: "су" });
  ops = setOp(ops, { t: "about", k: "fav_food", v: " суп " });
  ops = setOp(ops, { t: "about", k: "pets", v: "собака Рекс, хомяк, ,хомяк" });
  ops = setOp(ops, { t: "about", k: "shoe_size", v: "28" });
  const out = applyOps(ops, { profile: p, feedback }).profile;
  assert.deepEqual(out.about.map((a) => [a.id, a.text, a.kept]), [["fav_food", "суп", true], ["pets", "собака Рекс", true], ["pets", "хомяк", true]]);
  assert.equal(out.about[1].day, "2026-12-20", "an untouched value keeps its day");
  assert.ok(out.forgotten.includes(factPrint("пицца")) && !out.forgotten.includes(factPrint("су")));
  // Written again: welcome back.
  const again = applyOps([{ t: "about", k: "fav_food", v: "пицца" }], { profile: out, feedback }).profile;
  assert.ok(!again.forgotten.includes(factPrint("пицца")));
});

test("a name or an age a grown-up typed is locked against talk, clearing it unlocks", () => {
  const p = parseProfile(PROFILE), feedback = parseFeedback("");
  const set = applyOps([{ t: "field", k: "child_name", v: "Мария" }, { t: "field", k: "age", v: "6" }, { t: "field", k: "toy_name", v: "Бим" }], { profile: p, feedback }).profile;
  assert.deepEqual(set.locked, ["child_name", "age", "toy_name"]);
  assert.deepEqual(applyOps([{ t: "field", k: "age", v: "0" }], { profile: set, feedback }).profile.locked, ["child_name", "toy_name"]);
  // The favourites, by the names toy/brain/src/introduction.cpp asks for.
  const favourites = setOp(setOp([], { t: "field", k: "colour", v: "red" }), { t: "field", k: "animal", v: "лисы" });
  const out = applyOps(favourites, { profile: p, feedback }).profile;
  assert.deepEqual([out.fields.colour, out.fields.animal, out.locked], ["red", "лисы", ["colour", "animal"]]);
  assert.deepEqual(applyOps([{ t: "field", k: "colour", v: "" }], { profile: out, feedback }).profile.locked, ["animal"]);
});

test("the colours are the brain's own", () => {
  const nlu = readFileSync(new URL("../../toy/brain/src/nlu.cpp", import.meta.url), "utf8");
  const list = nlu.slice(nlu.indexOf("& colours()"), nlu.indexOf("findColour("));
  assert.deepEqual(Object.keys(COLOURS), [...list.matchAll(/\{"(\w+)", 0x/g)].map((m) => m[1]));
});

test("what Forget sends to the server is the fact itself, bars and all", () => {
  const m = { day: "2026-12-14", topic: "pets", text: "Есть кот | Мурзик" };
  assert.deepEqual(forgottenTexts([{ t: "forget", key: memoryKey(m) }, { t: "keep", key: "x|y|z", v: true }]), ["Есть кот | Мурзик"]);
});

test("maths practice (ADR 0018) round trips, broken lines are dropped", () => {
  const text = PROFILE.replace("memory=2026-12-14", "practice=0\nsum=7x4|0|2026-12-25|2026-12-24\nmaths=2026-12|x|3|1|2\nmaths=2026-12|-|0|1|0\nmemory=2026-12-14");
  assert.equal(serializeProfile(parseProfile(text)), text);
  const p = parseProfile("sum=7x|0|2026-12-25|2026-12-24\nsum=7x4|9|2026-12-25|2026-12-24\nsum=7x4\nmaths=2026-12|?|1|0|0\nmaths=|||\n").practice;
  assert.deepEqual(p, { on: true, tellAnswers: true, hard: [], months: [] });
});

test("homework (ADR 0021): the answers switch and dividing round trip", () => {
  const text = PROFILE.replace("memory=2026-12-14", "homework=hints\nsum=28:4|0|2026-12-25|2026-12-24\nmaths=2026-12|:|1|0|0\nmemory=2026-12-14");
  const profile = parseProfile(text);
  assert.equal(serializeProfile(profile), text);
  assert.equal(profile.practice.tellAnswers, false);
  assert.equal(profile.practice.hard[0].sum, "28:4");
  const ops = setOp(setOp([{ t: "practiceOn", v: false }], { t: "tellAnswers", v: false }), { t: "tellAnswers", v: true });
  assert.equal(ops.length, 2);
  const after = applyOps(ops, { profile, feedback: parseFeedback("") }).profile.practice;
  assert.deepEqual([after.on, after.tellAnswers], [false, true]);
  assert.equal(parseProfile(PROFILE).practice.tellAnswers, true);
});

test("a grown-up removes a sum, deletes all results, switches practice off", () => {
  const profile = parseProfile(PROFILE + "sum=7x4|0|2026-12-25|2026-12-24\nsum=8+5|1|2026-12-27|2026-12-24\nmaths=2026-12|x|3|1|2\n");
  const feedback = parseFeedback("");
  const after = (ops) => applyOps(ops, { profile, feedback }).profile.practice;
  assert.deepEqual(after([{ t: "sumForget", key: "7x4" }]).hard.map((h) => h.sum), ["8+5"]);
  assert.deepEqual(after([{ t: "practiceClear" }]), { on: true, tellAnswers: true, hard: [], months: [] });
  const ops = setOp(setOp([], { t: "practiceOn", v: false }), { t: "practiceOn", v: true });
  assert.equal(ops.length, 1);
  assert.equal(after([{ t: "practiceOn", v: false }]).on, false);
  assert.ok(opsTouch(ops, "brain.profile") && !opsTouch(ops, "brain.feedback"));
  assert.equal(profile.practice.hard.length, 2); // the server's version is untouched
});

test("what saving removes is said before", () => {
  assert.deepEqual(removals([{ t: "forget", key: "a" }, { t: "forget", key: "b" }, { t: "markDelete", key: "c" }, { t: "avoidRemove", v: "x" }, { t: "practiceClear" }, { t: "about", k: "pets", v: " " }]),
    ["2 facts", "1 answer", "1 mark", "1 topic to avoid", "all maths results"]);
  assert.deepEqual(removals([{ t: "field", k: "age", v: "6" }, { t: "keep", key: "a", v: true }, { t: "about", k: "pets", v: "кот" }]), []);
});
