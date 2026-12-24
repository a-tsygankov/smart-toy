import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import * as S from "../public/toy-state.js";
import { STAT } from "../public/toy-hints.js";

const file = (p) => readFileSync(new URL(p, import.meta.url), "utf8");
const about = { child: "Андрюша", toy: "Киса", facts: 1, about: 2, games: 13, marks: 0, at: "2026-12-24T12:00", minutesAgo: 5 };

test("a state is described in words", () => {
  assert.equal(S.who(about), "Андрюша and Киса");
  assert.equal(S.who({ child: "", toy: "" }), "a child without a name yet");
  assert.equal(S.contents(about), "1 fact, 2 answers about the child, 13 games played, 0 marks");
  assert.equal(S.when(about), "2026-12-24 12:00, 5 minutes ago");
  assert.equal(S.when({ ...about, minutesAgo: 60 }), "2026-12-24 12:00, 1 hour ago");
  assert.equal(S.when({ ...about, minutesAgo: 3 * 1440 + 5 }), "2026-12-24 12:00, 3 days ago");
  assert.equal(S.when({ ...about, minutesAgo: -1 }), "2026-12-24 12:00, which is later than now");
});

test("the file's name is safe on every system", () => {
  const name = (child) => S.fileName(JSON.stringify({ at: "2026-12-24T12:00", profile: ["version=2", "child_name=" + child] }));
  assert.equal(name("Андрюша"), "toy-Андрюша-2026-12-24.json");
  assert.equal(name("../a:b*?"), "toy-a-b-2026-12-24.json");
  assert.equal(name(""), "toy-2026-12-24.json");
  assert.equal(S.fileName('{"at":"2026-12-24T12:00"}'), "toy-2026-12-24.json");
});

test("the page, the toy and the server agree on sizes and names", () => {
  assert.equal(S.MAX_BYTES, 900 * 1024);
  assert.match(file("../../toy/bridge/include/toy/bridge/toy_state.hpp"), /kMaxStateBytes = 900 \* 1024;/);
  assert.match(file("../src/worker.ts"), /MAX_BLOB = 1024 \* 1024;/);
  assert.match(file("../../toy/CMakeLists.txt"), /_toy_state,/);
  // Forgetting in the parent app reaches the copy kept for "Go back".
  for (const f of ["../public/parent/parent.js", "../../toy/backends/web/src/web_main.cpp", "../../toy/backends/sim/src/main.cpp"])
    assert.ok(file(f).includes("brain.before_import"), f);
});

test("the memory in numbers", () => {
  const s = { since: "2026-12-14", lastTalk: "2026-12-20T20:40", facts: 10, most: 300, real: 6, imagined: 2, past: 0, over: 1, kept: 0, concerns: 1, week: 4, about: 8, fields: 7, fieldsAll: 16,
    topics: [["activities", 2], ["pets", 1]], games: [["riddle", 3], ["guess_me", 1]], sumsAlone: 0, sumsHelped: 0, sumsTold: 0, sumsWaiting: 0, marks: 0, bytes: 2776 };
  const rows = Object.fromEntries(S.statRows(s, "2026-12-24"));
  assert.equal(rows["Remembers since"], "2026-12-14, 10 days");
  assert.equal(rows["Kinds of facts"], "6 true now, 1 over by now, 2 made up in play, 1 for a grown-up");
  assert.equal(rows.Games, "4: riddles 3, guess me 1");
  assert.equal(rows.Topics, "things done 2, pets 1");
  assert.equal(rows.Size, "2.7 KB");
  const nobody = Object.fromEntries(S.statRows({ ...s, since: "", lastTalk: "", facts: 0, real: 0, imagined: 0, over: 0, concerns: 0, topics: [], games: [] }, "2026-12-24"));
  assert.deepEqual([nobody["Remembers since"], nobody.Games, nobody["Kinds of facts"]], ["–", "–", "–"]);
  for (const k of Object.keys(rows)) assert.ok(STAT[k]?.ru, k);
});
