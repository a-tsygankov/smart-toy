import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import * as W from "../public/toy-hints.js";
import * as T from "../public/toy-ui.js";

const file = (p) => readFileSync(new URL(p, import.meta.url), "utf8");
const isHint = (v) => typeof v?.en === "string";
function* hints(v, path) {
  if (isHint(v)) yield [path, v];
  else if (typeof v === "object") for (const [k, x] of Object.entries(v)) yield* hints(x, path + "." + k);
}

test("every hint is in both languages, and short", () => {
  let n = 0;
  for (const [path, { en, ru }] of hints(W, "")) {
    ++n;
    assert.ok(en && !/[а-яё]/i.test(en), path + " en");
    assert.match(ru, /[а-яё]/i, path + " ru");
    for (const text of [en, ru]) assert.ok(text.length <= 230, `${path}: ${text.length} characters`);
  }
  assert.ok(n > 100);
});

test("every mark, setting and indicator has a hint in both languages", () => {
  for (const t of T.TOPICS) assert.ok(isHint(t.hint), t.id);
  const all = { character: "trumbo", material: "1", quality: "0", drawing: "0", rotation: 0, autoRotate: false, movement: "0", preview: "0" };
  for (const i of [...T.looksItems(all), ...T.modelItems(true, "Online models")]) assert.ok(isHint(i.hint), i.id);
  for (const band of T.bandChoices()) assert.ok(isHint(band.hint), band.label);
  for (const s of [{}, { mode: "listening", muted: true, saving: { off: true } }, { mode: "odd", voice: { off: true }, llm: { state: "offline", providers: [{ name: "a", state: "off" }] } }])
    for (const i of T.healthItems(s)) assert.ok(isHint(i.hint), i.id);
});

test("an indicator's hint explains its value", () => {
  const hint = (s, id) => T.healthItems(s).find((i) => i.id === id).hint.en;
  assert.ok(hint({ muted: true }, "mic").includes(W.VALUE.micMuted.en));
  assert.ok(hint({ mode: "RESTING" }, "state").includes(W.MODE.resting.en));
  const two = (first) => ({ llm: { state: "online", providers: [{ name: "a", state: first }, { name: "b", state: "ready" }] } });
  assert.ok(hint(two("resting"), "llm").includes(W.VALUE.llmSpare.en));
  assert.ok(!hint(two("off"), "llm").includes(W.VALUE.llmSpare.en));
});

test("every setting named in the pages has its words", () => {
  for (const page of ["../public/app.js", "../../toy/backends/sim/ui/desktop.js"])
    for (const [, group, name] of file(page).matchAll(/\b(SET|GROUP|KNOW|SHEET|CHOICE)\.(\w+)/g)) assert.ok(W[group][name], `${page}: ${group}.${name}`);
});

test("every written conversation is described in Russian too", () => {
  assert.deepEqual(Object.keys(W.ABOUT_RU).sort(), JSON.parse(file("../public/scenarios.json")).scenarios.map((s) => s.id).sort());
});

test("the page for grown-ups keeps the hints for offline use", () => {
  const sw = file("../public/parent/sw.js");
  for (const f of ["/toy-hints.js", "/sim-ui/hint.js", "/sim-ui/hints.js", "/sim-ui/dom.js"]) assert.ok(sw.includes(`"${f}"`), f);
});
