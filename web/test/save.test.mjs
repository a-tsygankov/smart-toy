// The hosted toy's saves against the Worker, with SQLite in place of D1:
// an old open page cannot save over newer memory.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { Saver } from "../public/save.js";
import worker from "../src/worker.ts";

const sql = new DatabaseSync(":memory:");
sql.exec(readFileSync(new URL("../migrations/0001_init.sql", import.meta.url), "utf8"));
const bound = (s, a) => ({
  bind: (...more) => bound(s, more.map((v) => (v instanceof ArrayBuffer ? new Uint8Array(v) : v))),
  all: async () => ({ results: s.all(...a) }), first: async () => s.get(...a) ?? null, run: async () => s.run(...a),
});
const env = { DB: { prepare: (q) => bound(sql.prepare(q), []) }, SIM_PASSCODE: "test" };
const login = await worker.fetch(new Request("https://x/login", { method: "POST", body: new URLSearchParams({ user: "ann", passcode: "test" }) }), env);
const cookie = login.headers.get("set-cookie").split(";")[0];

const P = "brain.profile";
const bytes = (s) => new TextEncoder().encode(s);
const wait = () => new Promise((r) => setTimeout(r, 3)); // versions are times in milliseconds
const stored = async (key) => (await (await call("/api/storage")).json())[key]?.replace(/-/g, "+").replace(/_/g, "/");
const text = async (key) => { const v = await stored(key); return v === undefined ? null : Buffer.from(v, "base64").toString(); };
const call = (path, init = {}) => worker.fetch(new Request("https://x" + path, { ...init, headers: { ...init.headers, cookie } }), env);

/** A page that has just loaded the toy from the server. */
async function page(api = call) {
  const log = { saved: [], failed: [], changed: 0 };
  const s = new Saver({ api, saved: (k) => log.saved.push(k), failed: (k) => log.failed.push(k), changed: () => log.changed++, delay: 1e6 });
  for (const [key, { updated }] of Object.entries(await (await call("/api/storage?versions=1")).json())) s.versions.set(key, updated);
  return { log, s, async put(key, value) { await wait(); s.queue(key, value === null ? null : bytes(value)); await s.flush(); } };
}

test("a page saves, deletes and saves again", async () => {
  const a = await page();
  await a.put(P, "one"); await a.put(P, "two"); await a.put(P, null);
  assert.equal(await text(P), null);
  await a.put(P, "three");
  assert.equal(await text(P), "three");
  assert.deepEqual([a.log.saved.length, a.log.failed, a.log.changed], [4, [], 0]);
});

test("a page left open cannot put its old toy over a newer one", async () => {
  const old = await page(), now = await page();
  await now.put(P, "a week of memories");
  await old.put(P, "the first day");
  assert.equal(await text(P), "a week of memories");
  assert.equal(old.log.changed, 1);
  // What belongs to the same toy stops too, other settings go on.
  await old.put("brain.talk", "old talk"); await old.put(P, "again"); await old.put("brain.feedback", "3");
  assert.equal(await text("brain.talk"), null);
  assert.equal(await text(P), "a week of memories");
  assert.equal(await text("brain.feedback"), "3");
  await now.put(P, "more");
  assert.equal(await text(P), "more");
});

test("a lost answer does not make a page's own save look like somebody else's", async () => {
  let lose = false;
  const a = await page(async (path, init) => { const r = await call(path, init); if (lose) { lose = false; throw new Error("offline"); } return r; });
  lose = true;
  await a.put(P, "sent, but no answer");
  assert.deepEqual(a.log.failed, [P]);
  await a.put(P, "next");
  assert.equal(await text(P), "next");
  assert.equal(a.log.changed, 0);
});
