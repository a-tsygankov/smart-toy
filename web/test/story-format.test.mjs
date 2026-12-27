import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { EXPECTATIONS, readStories, storyProblem } from "../public/sim-ui/runs.js";

const source = (path) => readFileSync(new URL("../../" + path, import.meta.url), "utf8");
const doc = source("docs/protocols/story-v1.md");
const strings = (text) => [...text.matchAll(/"(\w+)"/g)].map((m) => m[1]);

test("the example in the description is a story that can be opened", () => {
  const [s] = readStories(doc.match(/```json\n([\s\S]*?)```/)[1]);
  assert.equal(s.id, "my-trip");
});

test("the built-in conversations pass the check for files", () => {
  for (const s of JSON.parse(source("web/public/scenarios.json")).scenarios) assert.equal(storyProblem(s), "", s.id);
});

test("the page, the description and the toy know the same words", () => {
  const own = strings(source("toy/bridge/src/scenario_run.cpp").match(/kExpectations\[\] = \{([\s\S]*?)\};/)[1]);
  assert.deepEqual([...EXPECTATIONS].sort(), own.sort());
  const profile = source("toy/brain/src/profile.cpp");
  const topics = strings(profile.match(/memoryTopics\(\) \{([\s\S]*?)\};/)[1]);
  const fields = [...profile.match(/aboutFields\(\) \{([\s\S]*?)\n {4}\};/)[1].matchAll(/\{"(\w+)"/g)].map((m) => m[1]);
  assert.ok(topics.length > 5 && fields.length > 10);
  for (const word of [...own, ...topics, ...fields]) assert.ok(doc.includes("`" + word + "`"), word);
});
