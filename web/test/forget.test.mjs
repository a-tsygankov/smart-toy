// Forget in the parent app reaches marks and comments: /api/parent/forget of
// the Worker, against SQLite in place of D1.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { forgetIn, forgetInComments, saveComment } from "../src/worker.ts";

const sql = new DatabaseSync(":memory:");
const migrate = (f) => sql.exec(readFileSync(new URL("../migrations/" + f, import.meta.url), "utf8"));
const bound = (s, a) => ({
  bind: (...more) => bound(s, more),
  first: async () => s.get(...a) ?? null,
  all: async () => ({ results: s.all(...a) }),
  run: async () => s.run(...a),
});
const env = { DB: { prepare: (q) => bound(sql.prepare(q), []) }, BUILD_SHA: "abc" };
const post = (body) => new Request("https://x/", { method: "POST", body: JSON.stringify(body) });
const forget = async (user, body) => {
  const r = await forgetInComments(env, user, post(body));
  return [r.status, await r.json()];
};
const row = (id) => sql.prepare("SELECT * FROM comments WHERE id = ?").get(id);

const FACT = 'Есть собака "Рекс".', shot = "data:image/jpeg;base64,/9j/4AAQ";
const mark = (more = {}) => ({
  kind: "mark", category: "wrong_fact", text: "Собаки Рекса у нас нет!", better: "Расскажи про Рекса", line: "Как там твоя собака Рекс?",
  state: { profile: { memories: [{ day: "2026-12-20", topic: "pets", text: FACT }, { day: "2026-12-20", topic: "family", text: "Есть брат Петя." }] }, turns: ["Как дела?"] },
  log: [{ who: "child", text: "у меня живёт собака Рекс" }, { who: "child", text: "и брат Петя" }],
  llm: { prompts: {}, calls: [{ user: JSON.stringify({ known: { memories: ["1) 2026-12-20, pets: " + FACT, "2) 2026-12-20, family: Есть брат Петя."] } }) }] },
  screenshot: shot, screenshotNow: shot, screenshotWindow: shot, ...more,
});

migrate("0002_comments.sql");
migrate("0003_window_screenshot.sql");
sql.prepare("INSERT INTO comments (created_at, user, kind, line, state, log) VALUES ('2026-12-01', 'ann', 'mark', ?, ?, ?)")
  .run(mark().line, JSON.stringify(mark().state), JSON.stringify(mark().log));
const before = { ...row(1) };
migrate("0010_comments_forget.sql");

test("a forgotten fact leaves the grown-up's own marks, nothing else does", async () => {
  await saveComment(env, "ann", post(mark()));
  await saveComment(env, "bob", post(mark()));
  await saveComment(env, "ann", post(mark({ line: "Привет!", log: [{ who: "toy", text: "Привет!" }] })));
  assert.deepEqual(await forget("ann", { texts: [FACT] }), [200, { cleared: 2, after: 4, more: false }]);
  const r = row(2);
  assert.equal(r.line, "[forgotten]");
  assert.ok(!/Рекс/.test(r.state + r.log + r.llm), r.state + r.log + r.llm);
  assert.ok([r.state, r.log, r.llm].every((v) => /Петя/.test(v)), "the other fact stays");
  assert.deepEqual(JSON.parse(JSON.parse(r.llm).calls[0].user).known.memories[0], "1) 2026-12-20, pets: [forgotten]");
  assert.deepEqual([r.screenshot, r.screenshot_now, r.screenshot_window], ["", "", ""]);
  assert.deepEqual([r.text, r.better], [mark().text, mark().better], "a grown-up's own words stay");
  // Known to the toy, not talked about: the pictures cannot show it.
  assert.ok(!/Рекс/.test(row(4).state) && row(4).screenshot === shot);
  assert.match(row(3).state, /Рекс/, "another grown-up's toy");
});

test("what was stored before the change stays as it was", () => {
  assert.deepEqual({ ...row(1) }, { ...before, forgettable: 0 });
});

test("many comments go a few at a time", async () => {
  for (let i = 0; i < 12; ++i) await saveComment(env, "cat", post(mark()));
  let after = 0, more = true, cleared = 0, asked = 0;
  while (more) {
    const [, r] = await forget("cat", { texts: [FACT], after });
    assert.ok(r.cleared <= 5);
    ({ after, more } = r);
    cleared += r.cleared;
    asked++;
  }
  assert.deepEqual([cleared, asked], [12, 3]);
});

test("a line goes when it holds the telling words of the fact, not for one of them", () => {
  const clean = forgetIn("Есть собака Рекс.");
  for (const said of ["я видел собаку Рекса", "Собака у меня, Рекс!"]) assert.equal(clean(said), "[forgotten]");
  for (const said of ["я видел собаку", "Рекс пришёл", "есть хочу"]) assert.equal(clean(said), said);
  assert.equal(forgetIn("Да")("Да, дача"), "[forgotten], дача");
  assert.equal(forgetIn("a+b (c)")("x a+b (c) y"), "x [forgotten] y");
  // Too long and cut off, so not JSON any more.
  assert.equal(clean('{"memories":["Есть собака Рекс.", "Есть бр'), '{"memories":["[forgotten]", "Есть бр');
  assert.equal(forgetIn(FACT)('{"m":["Есть собака \\"Рекс\\".'), '{"m":["[forgotten]');
  assert.deepEqual(clean({ n: 1, ok: true, none: null }), { n: 1, ok: true, none: null });
});

test("nothing to forget is refused", async () => {
  for (const bad of [{}, { texts: [] }, { texts: [" "] }, { texts: "x" }, null]) assert.equal((await forget("ann", bad))[0], 400);
});
