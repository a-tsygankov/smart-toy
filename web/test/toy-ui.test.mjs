import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import * as T from "../public/toy-ui.js";

const file = (p) => readFileSync(new URL(p, import.meta.url), "utf8");

test("the page and version.json name the same version", () => {
  const ui = JSON.parse(file("../public/version.json")).ui;
  assert.match(file("../public/app.js"), new RegExp(`UI_VERSION = "${ui.replaceAll(".", "\\.")}"`));
});

test("every kind of line, and no line, can be marked", () => {
  for (const on of ["device", "person", "note", "none"]) assert.ok(T.TOPICS.some((t) => t.on.includes(on)), on);
  const toy = { id: "1", role: "device" }, child = { id: "2", role: "person" };
  assert.equal(T.markKind({ line: null, topic: "ui" }), "general");
  assert.equal(T.markKind({ line: toy, topic: "too_hard" }), "mark");
  assert.equal(T.markKind({ line: toy, topic: "speech" }), "comment");
  assert.equal(T.markKind({ line: child, topic: "speech" }), "comment");
});

test("the reasons for a mark are the brain's own", () => {
  const cpp = file("../../toy/brain/src/feedback.cpp");
  for (const t of T.TOPICS.filter((t) => t.better)) assert.ok(cpp.includes(`"${t.id}"`), t.id);
});

const item = (s, id) => T.healthItems(s).find((i) => i.id === id);

test("the indicators keep their places whatever happens", () => {
  const ids = ["state", "mood", "llm", "mic", "voice", "saving"];
  assert.deepEqual(T.healthItems({}).map((i) => i.id), ids);
  for (const i of T.healthItems({})) assert.ok(i.hint && i.value, i.id);
});

test("the LLM indicator names provider, model and speed", () => {
  const ready = { name: "groq", model: "meta/llama-3.3-70b", state: "ready", lastMs: 640 };
  const i = item({ llm: { state: "online", providers: [ready] } }, "llm");
  assert.equal(i.label, "LLM · groq");
  assert.equal(i.value, "llama-3.3-70b · 0.6 s");
  assert.equal(i.level, "ok");
  assert.equal(item({ llm: { state: "offline", providers: [{ ...ready, state: "resting" }] } }, "llm").level, "bad");
  assert.equal(item({ llm: { state: "none", providers: [] } }, "llm").value, "None, script only");
});

test("the model can be changed from its indicator, even when there is none", () => {
  for (const llm of [{ state: "none", providers: [] }, { state: "online", providers: [{ name: "groq", state: "ready" }] }]) {
    assert.deepEqual(item({ llm, llmChange: true }, "llm").actions.map(({ id, label }) => [id, label]), [["change", "Change model"]]);
    assert.equal(item({ llm }, "llm").actions, undefined);
  }
  assert.deepEqual(T.modelItems(true, "Default models").map((i) => i.value), ["My own server", undefined]);
  assert.equal(T.modelItems(false, "Default models")[0].value, "Default models");
});

test("a muted microphone never looks ready", () => {
  assert.equal(item({ muted: true, mic: { listening: true, level: 1 } }, "mic").value, "Muted");
  assert.equal(item({ mic: { available: false } }, "mic").value, "None, type");
  assert.equal(item({ mic: { listening: true, level: 0.5 } }, "mic").level, "active");
});

test("settings show only what applies", () => {
  assert.deepEqual(T.looksItems({ character: "fox" }).map((i) => i.id), ["character"]);
});

test("the default models are listed with how each one is", () => {
  const p = (name, state, more) => ({ name, model: "", state, ...more });
  assert.deepEqual(T.modelLines({ state: "online", providers: [p("llamacpp", "ready", { model: "gemma" }), p("ollama", "unchecked"), { name: "groq" }] }),
    ["llamacpp (gemma): ready", "ollama: not checked yet", "groq"]);
  assert.deepEqual(T.modelLines({ state: "none", providers: [] }), ["None is set up, so the toy would follow its own script."]);
  assert.deepEqual(T.modelLines({ state: "unchecked", providers: [] }), ["Checking…"]);
});

test("a provider that is off does not make the one that answers look troubled", () => {
  const gemini = { name: "gemini", model: "gemini-flash-lite-latest", state: "ready", lastMs: 631, keyFrom: "cloud-secrets.local.env" };
  const before = (state) => ({ state: "limited", providers: [{ name: "cloudflare", state, why: "key refused (HTTP 403)", restMs: 1000 }, gemini] });
  const i = item({ llm: before("off") }, "llm");
  assert.equal(i.level, "ok");
  assert.equal(i.details[0], "Answers now: gemini");
  assert.match(i.details[2], /key from cloud-secrets\.local\.env$/);
  assert.equal(item({ llm: before("resting") }, "llm").level, "warn");
  assert.equal(T.modelNow(before("off")), "Answers now: gemini (gemini-flash-lite-latest)");
  assert.equal(T.modelNow({ state: "none" }), "");
});

test("a default model can be picked when there is more than one", () => {
  const a = { name: "llamacpp", model: "gemma", state: "ready" }, b = { name: "ollama", model: "", state: "resting", why: "is not running", restMs: 60000 };
  assert.deepEqual(T.modelPicks({ providers: [a, b] }).map((m) => [m.name, m.ready]), [["llamacpp", true], ["ollama", false]]);
  assert.match(T.modelPicks({ providers: [a, b] })[1].text, /^ollama: is not running/);
  assert.deepEqual(T.modelPicks({ providers: [a] }), []);
  assert.deepEqual(T.modelPicks({ state: "none" }), []);
});

test("disabled avatars are absent from both character selectors",()=>{
 assert.deepEqual(T.LOOKS.character.map(([id])=>id),["trumbo"]);
 const app=file("../public/app.js"),flat=app.match(/const FLAT = (.*);/)[1];
 const choices=JSON.parse(flat);
 assert.deepEqual(choices.map(([id])=>id),["bubo","plush","robot"]);
 assert.deepEqual(T.looksItems({character:"trumbo"},choices)[0].options.map(o=>o.value),["trumbo","bubo","plush","robot"]);
});
