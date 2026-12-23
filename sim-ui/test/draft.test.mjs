import { test } from "node:test";
import assert from "node:assert/strict";
import { lineNow, readDraft, sameLine, worthKeeping, writeDraft } from "../dist/draft.js";

const line = { id: "7", role: "device", who: "Toy", text: "Hello" };
const draft = (more) => ({ line, topic: "bug", picked: false, note: "", better: "", shot: "data:x", useShot: true, at: "t", ...more });

test("only a draft with something in it is kept", () => {
  assert.equal(worthKeeping(null), false);
  assert.equal(worthKeeping(draft({ note: "  " })), false);
  assert.equal(worthKeeping(draft({ note: "a" })), true);
  assert.equal(worthKeeping(draft({ picked: true })), true);
});

test("a draft comes back as it was", () => {
  let kept = "";
  const d = draft({ note: "wrong", better: "right" });
  writeDraft(d, (v) => { kept = v; return true; });
  assert.deepEqual(readDraft(kept), d);
  writeDraft(null, (v) => { kept = v; return true; });
  assert.equal(readDraft(kept), null);
  for (const bad of [null, "", "{", "3", '{"note":"x"}']) assert.equal(readDraft(bad), null);
});

test("no room for the picture does not lose the words", () => {
  let kept = "";
  writeDraft(draft({ note: "wrong", shot: "x".repeat(500) }), (v) => { if (v.length > 400) return false; kept = v; return true; });
  assert.equal(readDraft(kept).note, "wrong");
  assert.equal(readDraft(kept).shot, "");
});

test("an id that now belongs to another line is not used", () => {
  assert.equal(lineNow(null, () => line), null);
  assert.equal(lineNow({ ...line }, () => line), line);
  assert.deepEqual(lineNow(line, () => ({ ...line, text: "Bye" })), { ...line, id: "" });
  assert.deepEqual(lineNow(line, () => undefined), { ...line, id: "" });
  assert.equal(sameLine(line, { ...line }), true);
  assert.equal(sameLine(line, null), false);
});
