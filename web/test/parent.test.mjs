import { test } from "node:test";
import assert from "node:assert/strict";
import {
  addAvoid, bandFor, currentAge, parseFeedback, parseProfile, serializeFeedback, serializeProfile, validBirthday,
} from "../public/parent/model.js";
import { applyOps, markKey, memoryKey, opsTouch, setOp } from "../public/parent/ops.js";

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
