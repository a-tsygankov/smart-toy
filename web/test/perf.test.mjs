// /api/perf of the Worker (docs/protocols/perf-log-v1.md), against SQLite in place of D1.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { perf } from "../src/worker.ts";

const sql = new DatabaseSync(":memory:");
sql.exec(readFileSync(new URL("../migrations/0005_perf.sql", import.meta.url), "utf8"));
const bound = (s, a) => ({
  bind: (...more) => bound(s, more),
  all: async () => ({ results: s.all(...a) }),
  run: async () => s.run(...a),
});
const env = { DB: { prepare: (q) => bound(sql.prepare(q), []) }, BUILD_SHA: "abcdef0123" };
const ask = async (method, body, query = "") => {
  const r = await perf(env, "ann", new Request("https://x/api/perf" + query, { method, body: body && JSON.stringify(body) }));
  return [r.status, await r.json()];
};
const row = (o) => ({ t: "use", at: new Date().toISOString(), run: "web-1", seconds: 30, busy: 5, ...o });

test("rows come back in order without the reviewer, with the version filled in", async () => {
  assert.equal((await ask("POST", [row({ t: "run" })]))[0], 200);
  assert.equal((await ask("POST", [row({ busy: 6 }), row({ busy: 7 })]))[0], 200);
  const [, rows] = await ask("GET");
  assert.deepEqual(rows.map((r) => [r.t, r.busy, r.build]), [["run", 5, "abcdef0"], ["use", 6, undefined], ["use", 7, undefined]]);
  assert.ok(!JSON.stringify(rows).includes("ann"));
});

test("old rows are not shown, and go when a page starts", async () => {
  const old = (days) => sql.prepare("INSERT INTO perf (at, user, rows) VALUES (?, 'x', ?)").run(new Date(Date.now() - days * 86400_000).toISOString(), JSON.stringify([row({ busy: days })]));
  old(10); old(100);
  assert.equal((await ask("GET"))[1].length, 3);
  assert.equal((await ask("GET", undefined, "?days=30"))[1].length, 4);
  await ask("POST", [row({ t: "run" })]);
  assert.equal(sql.prepare("SELECT count(*) AS n FROM perf").get().n, 4);
});

test("what is no performance log is refused", async () => {
  for (const bad of [{}, [], [null], [row({ t: "x" })], [row({ run: "desktop-1" })], [row({ at: 5 })], Array(501).fill(row())])
    assert.equal((await ask("POST", bad))[0], 400);
  assert.equal((await ask("POST", [row({ x: "y".repeat(70000) })]))[0], 413);
  assert.equal((await ask("DELETE"))[0], 405);
});

test("perf-report.mjs reads a log file and a query's answer", () => {
  const dir = mkdtempSync(join(tmpdir(), "perf-")), script = fileURLToPath(new URL("../perf-report.mjs", import.meta.url));
  writeFileSync(join(dir, "a.jsonl"), JSON.stringify(row({ run: "desktop-1", cpu: 5 })) + "\n" + JSON.stringify(row({ run: "desktop-1", cpu: 5 })) + "\n");
  writeFileSync(join(dir, "b.json"), JSON.stringify([{ results: [{ rows: JSON.stringify([row()]) }] }]));
  const text = execFileSync(process.execPath, [script, "--days", "2", join(dir, "a.jsonl"), join(dir, "b.json")], { encoding: "utf8" });
  assert.match(text, /## Desktop simulator[\s\S]*## Hosted simulator/);
});
