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

test("a muted microphone never looks ready", () => {
  assert.equal(item({ muted: true, mic: { listening: true, level: 1 } }, "mic").value, "Muted");
  assert.equal(item({ mic: { available: false } }, "mic").value, "None, type");
  assert.equal(item({ mic: { listening: true, level: 0.5 } }, "mic").level, "active");
});

test("settings show only what applies", () => {
  assert.deepEqual(T.looksItems({ character: "fox" }).map((i) => i.id), ["character"]);
});
