// /api/runs of the Worker (ADR 0014), against SQLite in place of D1.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { runs } from "../src/worker.ts";

const sql = new DatabaseSync(":memory:");
sql.exec(readFileSync(new URL("../migrations/0004_runs.sql", import.meta.url), "utf8"));
const bound = (s, a) => ({
  bind: (...more) => bound(s, more),
  first: async () => s.get(...a) ?? null,
  all: async () => ({ results: s.all(...a) }),
  run: async () => s.run(...a),
});
const env = { DB: { prepare: (q) => bound(sql.prepare(q), []) }, BUILD_SHA: "abc" };
const ask = async (user, method = "GET", id = "", body) => {
  const r = await runs(env, user, new Request("https://x/api/runs/" + id, { method, body: body && JSON.stringify(body) }), id);
  return [r.status, await r.json()];
};
const record = (id, more) => ({ format: 1, head: { id, build: "" }, turns: [], ...more });

test("a run is kept, listed newest first, read by every reviewer and deleted only by its author", async () => {
  assert.equal((await ask("ann", "POST", "", record("2026-0", { opening: "Привет" })))[0], 200);
  assert.equal((await ask("bob", "POST", "", record("2027-0")))[0], 200);
  assert.deepEqual((await ask("bob"))[1], [{ id: "2027-0", build: "abc" }, { id: "2026-0", build: "abc" }]);
  assert.equal((await ask("bob", "GET", "2026-0"))[1].opening, "Привет");
  assert.equal((await ask("bob", "DELETE", "2026-0"))[0], 403);
  assert.equal((await ask("ann", "DELETE", "2026-0"))[0], 200);
  assert.equal((await ask("ann", "GET", "2026-0"))[0], 404);
});

test("keeping it again changes nothing, another run with its id is refused", async () => {
  const [, kept] = await ask("bob", "GET", "2027-0");
  assert.equal((await ask("ann", "POST", "", kept))[0], 200);
  assert.equal((await ask("ann", "POST", "", { ...kept, opening: "x" }))[0], 409);
  assert.equal((await ask("bob", "GET", "2027-0"))[1].opening, undefined);
});

test("what is not a run is refused", async () => {
  for (const bad of [{}, record("../x"), record("a", { format: 2 }), record("a", { turns: 1 }), null])
    assert.equal((await ask("ann", "POST", "", bad ?? "null"))[0], 400);
  assert.equal((await ask("ann", "POST", "", record("big", { opening: "я".repeat(1024 * 1024) })))[0], 413);
  assert.equal((await ask("ann", "GET", "a'b"))[0], 404);
});
