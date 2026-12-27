import { test } from "node:test";
import assert from "node:assert/strict";
import { Greeting } from "../public/greeting.js";

function setUp() {
  const said = [], toy = { busy: false };
  return { said, toy, g: new Greeting((text) => !toy.busy && !!said.push(text)) };
}

test("the first line is said once, at the first click", () => {
  const { g, said } = setUp();
  g.unheard("Привет!");
  g.unheard("Ты тут?");
  g.step();
  assert.deepEqual(said, []);
  g.click(); g.step(); g.step();
  g.click(); g.step();
  assert.deepEqual(said, ["Привет!"]);
});

test("a busy toy is asked again until the child does something", () => {
  const { g, said, toy } = setUp();
  toy.busy = true;
  g.unheard("Привет!");
  g.click(); g.step();
  toy.busy = false;
  g.step();
  assert.deepEqual(said, ["Привет!"]);

  const other = setUp();
  other.g.unheard("Привет!");
  other.g.click(); other.g.cancel(); other.g.step();
  assert.deepEqual(other.said, []);
});

test("a greeting that was heard is not repeated", () => {
  const { g, said } = setUp();
  g.click();
  g.unheard("Привет!");
  g.click(); g.step();
  assert.deepEqual(said, []);
});
