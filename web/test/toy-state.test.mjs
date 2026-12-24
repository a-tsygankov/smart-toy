import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import * as S from "../public/toy-state.js";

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
