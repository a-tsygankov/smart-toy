// The report of what the conversations found: the Worker's side against SQLite
// in place of D1, and what the page works out (public/report/model.js).
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { evidence, fixFrom, fixLink, fixName, groups, missing, results } from "../public/report/model.js";
import { findings, safeNext } from "../src/worker.ts";

const sql = new DatabaseSync(":memory:");
const migrations = new URL("../migrations/", import.meta.url);
for (const f of readdirSync(migrations).sort()) sql.exec(readFileSync(new URL(f, migrations), "utf8"));
const seeded = sql.prepare("SELECT * FROM findings").all();
const bound = (s, a) => ({ bind: (...more) => bound(s, more), first: async () => s.get(...a) ?? null, all: async () => ({ results: s.all(...a) }), run: async () => s.run(...a) });
const env = { DB: { prepare: (q) => bound(sql.prepare(q), []) } };
const ask = async (method = "GET", id = "", body) => {
  const r = await findings(env, "ann", new Request("https://x/api/findings/" + id, { method, body: body && JSON.stringify(body) }), id);
  return [r.status, await r.json()];
};
let runs = 0;
function play(line, ok, { model = "g/a", build = "b1", at = "2026-12-24T00:00:00Z", scenario = "s" } = {}) {
  const head = { id: `r${++runs}`, at, build, scenario: { id: scenario, title: "S" }, llm: { id: model } };
  sql.prepare("INSERT INTO runs VALUES (?, 'ann', ?, ?, ?)").run(head.id, at, JSON.stringify(head), JSON.stringify({ head, turns: [{ child: line, checks: [{ ok: true }, { ok }] }, { child: "no checks", checks: [] }, { child: "", checks: [{ ok }] }] }));
}

test("every seeded problem is tied to a line that exists", () => {
  const { scenarios } = JSON.parse(readFileSync(new URL("../public/scenarios.json", import.meta.url), "utf8"));
  assert.ok(seeded.length > 10);
  for (const f of seeded) if (f.line) assert.ok(scenarios.find((s) => s.id === f.scenario)?.turns.some((t) => t.child === f.line), f.id);
});

test("results of a line, each model on its newest build, without the runs that had no model", async () => {
  play("hi", false); play("hi", true, { build: "b2", at: "2026-12-25T00:00:00Z" }); play("hi", false, { model: "l/b" }); play("hi", false, { model: "script" });
  const [, data] = await ask();
  assert.ok(!data.lines.some((l) => l.line === "" || l.line === "no checks"));
  const r = results(data.lines).get("s\nhi");
  assert.deepEqual(r.models.map((m) => [m.model, m.good, m.tries]), [["g/a", 1, 1], ["l/b", 0, 1]]);
});

test("whether a fix holds is read from later runs only", async () => {
  const found = results((await ask())[1].lines), f = { scenario: "s", line: "hi", status: "open", changed_at: "" };
  assert.equal(evidence(f, found).text, "1 of 2 tries went well");
  assert.equal(evidence({ ...f, status: "fixed", changed_at: "2026-12-26" }, found).state, "waiting");
  assert.deepEqual([evidence({ ...f, status: "fixed", changed_at: "2026-12-24T12:00:00Z" }, found)].map((e) => [e.state, e.text])[0], ["good", "Since the fix, 1 of 1 tries went well"]);
  assert.equal(evidence({ ...f, line: "" }, found).text, "");
});

test("lines that fail often are suggested until they are in the report", async () => {
  for (let i = 0; i < 3; i++) play("bad", false);
  const [, data] = await ask(), found = results(data.lines);
  assert.deepEqual(missing(data.findings, found).map((r) => r.line), ["bad"]);
  assert.equal((await ask("POST", "", { title: " Bad line ", scenario: "s", line: "bad" }))[0], 200);
  assert.deepEqual(missing((await ask())[1].findings, found), []);
});

test("a problem is marked fixed, opened again, and not changed behind somebody's back", async () => {
  const get = async () => (await ask())[1].findings.find((f) => f.title === "Bad line");
  const f = await get();
  assert.equal((await ask("PATCH", f.id, { status: "fixed", fixed_in: "x", base: "old" }))[0], 409);
  assert.equal((await ask("PATCH", f.id, { status: "fixed", fixed_in: "x", base: f.changed_at }))[0], 200);
  const fixed = await get();
  assert.deepEqual([fixed.status, fixed.fixed_in, fixed.changed_by], ["fixed", "x", "ann"]);
  assert.equal((await ask("PATCH", f.id, { status: "open", base: fixed.changed_at }))[0], 200);
  assert.equal((await get()).fixed_in, "");
  assert.equal(groups((await ask())[1].findings).open.some((x) => x.id === f.id), true);
});

test("what is not a change is refused", async () => {
  assert.equal((await ask("POST", "", { title: " " }))[0], 400);
  assert.equal((await ask("POST", "", { title: "a", cause: "moon" }))[0], 400);
  assert.equal((await ask("PATCH", "matches", { status: "gone" }))[0], 400);
  assert.equal((await ask("DELETE", "matches"))[0], 405);
  assert.equal(safeNext("/report/"), "/report/");
  assert.equal(safeNext("//evil"), "/");
});

test("only this project's addresses become links", () => {
  assert.equal(fixFrom("PR 86"), "https://github.com/a-tsygankov/smart-toy/pull/86");
  assert.equal(fixFrom("by hand"), "by hand");
  assert.equal(fixName(fixLink(fixFrom("86"))), "PR 86");
  assert.equal(fixLink("javascript:alert(1)"), "");
});
