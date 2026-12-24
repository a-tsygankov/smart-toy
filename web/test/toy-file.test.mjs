import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import * as F from "../public/parent/toy-file.js";
import { storyFile } from "../public/toy-state.js";

const source = (p) => readFileSync(new URL(p, import.meta.url), "utf8");
const now = new Date("2026-12-24T12:00:00Z"), at = F.localTime(now);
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
about=pets|2026-12-14|0|кот Тири
played=riddle|4|2026-12-23
memory=2026-12-14|plans|Летом поедет на море.
last_talk=2026-12-23T18:00
`;
const NOTE = "version=1\nnote=2026-12-14||scary|ru|3-4|1|joke.ru.3|Страшная шутка||\n";
const talk = (when) => `version=1\nat=${when}\nturn=привет\tПривет, Маша!\n`;

// The server: texts with versions, and what a stale version does.
function server(texts) {
  const v = Object.fromEntries(Object.keys(texts).map((k) => [k, "1"]));
  const s = {
    texts: { ...texts }, v, dirty: () => s.edits, edits: false,
    read: async () => ({ texts: { ...s.texts }, versions: { ...v } }),
    async put(key, text, version) {
      if (version !== undefined && version !== (v[key] ?? "")) throw new Error("409");
      s.texts[key] = text;
      v[key] = String(+(v[key] ?? 0) + 1);
    },
    async remove(key) { delete s.texts[key]; delete v[key]; },
  };
  return s;
}

test("a toy saved in the parent app comes back the same", async () => {
  const s = server({ [F.PROFILE]: PROFILE, [F.MARKS]: NOTE, [F.TALK]: talk(at), "brain.voice": "x" });
  const ask = F.fileDesk(s, () => now), file = (await ask({ do: "save" })).text;
  const other = server({ [F.PROFILE]: "version=2\nchild_name=Петя\n" }), there = F.fileDesk(other, () => now);
  const { about } = await there({ do: "look", text: file });
  assert.deepEqual([about.child, about.toy, about.age, about.facts, about.about, about.games, about.marks, about.talk, about.minutesAgo], ["Маша", "Пушок", 5, 1, 1, 4, 1, true, 0]);
  assert.equal((await there({ do: "load", text: file })).ok, true);
  for (const key of [F.PROFILE, F.MARKS, F.TALK]) assert.equal(other.texts[key], s.texts[key], key);
  // And the earlier one can be had back, once.
  assert.equal((await there({ do: "undoable" })).about.child, "Петя");
  assert.equal((await there({ do: "undo" })).ok, true);
  assert.match(other.texts[F.PROFILE], /child_name=Петя/);
  assert.equal(other.texts[F.TALK], undefined);
  assert.equal((await there({ do: "undoable" })).about, null);
});

test("an old talk stays out, and an old copy is not offered", async () => {
  assert.deepEqual(JSON.parse(F.writeFile({ [F.PROFILE]: PROFILE, [F.TALK]: talk("2026-12-22T10:00") }, at, now.toISOString())).talk, []);
  const s = server({ [F.BEFORE]: F.writeFile({ [F.PROFILE]: PROFILE }, "2026-12-10T10:00", "2026-12-10T10:00:00Z") });
  assert.equal((await F.fileDesk(s, () => now)({ do: "undoable" })).about, null);
});

test("what cannot be a toy is refused, and nothing changes", async () => {
  const good = JSON.parse(F.writeFile({ [F.PROFILE]: PROFILE }, at, now.toISOString()));
  const bad = {
    "not a saved toy": "{}", "newer version": { ...good, version: 2 }, "when it was saved": { ...good, at: "2026-02-30T10:00" }, "is damaged": { ...good, profile: ["a\nb"] },
    "nothing in this file": { ...good, profile: [] }, "the age": { ...good, profile: ["age=999"] }, "unreadable date": { ...good, profile: ["memory=2026-02-30|pets|Есть кот."] },
    "more than 300 facts": { ...good, profile: Array(301).fill("memory=2026-12-01|pets|Есть кот.") }, "too long": { ...good, profile: ["memory=2026-12-01|pets|" + "а".repeat(601)] },
    "later than now": { ...good, at: "2027-03-15T18:00" }, "too big": "x".repeat(F.MAX_FILE + 1),
  };
  for (const [why, file] of Object.entries(bad)) {
    const s = server({ [F.PROFILE]: PROFILE }), r = await F.fileDesk(s, () => now)({ do: "load", text: typeof file === "string" ? file : JSON.stringify(file) });
    assert.equal(r.ok, false, why);
    assert.ok(r.text.includes(why), `${why}: ${r.text}`);
    assert.deepEqual(s.texts, { [F.PROFILE]: PROFILE }, why);
  }
});

test("unsaved edits and a toy that has just saved come first", async () => {
  const s = server({ [F.PROFILE]: PROFILE }), ask = F.fileDesk(s, () => now), text = (await ask({ do: "save" })).text;
  s.edits = true;
  assert.match((await ask({ do: "load", text })).text, /Save or discard/);
  s.edits = false;
  const read = s.read;
  s.read = async () => { const r = await read(); s.v[F.PROFILE] = "9"; return r; };
  assert.equal((await ask({ do: "load", text })).text, "409");
  assert.equal(s.texts[F.PROFILE], PROFILE);
});

test("a story's memory becomes a file with the grown-up's own marks", () => {
  const record = { head: { at: "2026-12-24T10:00:00Z", build: "abc" }, state: { at: "2026-12-20T20:40", profile: PROFILE, talk: talk("2026-12-20T20:40") } };
  const mine = F.writeFile({ [F.PROFILE]: "version=2\n", [F.MARKS]: NOTE }, at, now.toISOString());
  const s = F.readFile(storyFile(record, mine));
  assert.equal(s.origin, "story");
  assert.equal(s.texts[F.PROFILE], PROFILE);
  assert.equal(s.texts[F.MARKS], NOTE);
});

test("the limits are the toy's own", () => {
  assert.match(source("../../toy/brain/include/toy/brain/feedback.hpp"), /kMaxNotes = 100;/);
  assert.match(source("../../toy/brain/include/toy/brain/introduction.hpp"), /kTalkKeptMinutes = 12 \* 60;/);
  assert.match(source("../../toy/bridge/include/toy/bridge/toy_state.hpp"), /kUndoDays = 7;/);
  assert.match(source("../../toy/bridge/src/toy_state.cpp"), /kMaxTextChars = 600;/);
  for (const f of ["/parent/toy-file.js", "/toy-state.js"]) assert.ok(source("../public/parent/sw.js").includes(`"${f}"`), f);
});
