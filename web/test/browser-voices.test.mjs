import { test } from "node:test";
import assert from "node:assert/strict";
import { pickVoice, savedVoice, saveVoice, voiceChoices, voicesFor } from "../public/browser-voices.js";

const v = (name, lang, voiceURI = name) => ({ name, lang, voiceURI });
const MAC = [v("Samantha", "en-US"), v("Milena", "ru-RU"), v("Google русский", "ru-RU"), v("Milena (Enhanced)", "ru-RU"), v("Rune", "run-BI")];
const store = (o = {}) => ({ getItem: (k) => o[k] ?? null, setItem: (k, x) => { o[k] = x; }, removeItem: (k) => { delete o[k]; } });

test("only voices of the language, better ones first", () => {
  assert.deepEqual(voicesFor(MAC, "ru").map((x) => x.name), ["Milena (Enhanced)", "Google русский", "Milena"]);
  assert.deepEqual(voicesFor([v("Android", "ru_RU")], "ru").length, 1);
  assert.equal(voicesFor([MAC[1], MAC[1]], "ru").length, 1);
});

test("the chosen voice speaks; without it the best one does", () => {
  assert.equal(pickVoice(MAC, "ru", "Milena").name, "Milena");
  assert.equal(pickVoice(MAC, "ru", "").name, "Milena (Enhanced)");
  assert.equal(pickVoice(MAC, "ru", "gone").name, "Milena (Enhanced)");
  assert.equal(pickVoice(MAC, "en", "Milena").name, "Samantha");
  assert.equal(pickVoice([], "ru", "Milena"), null);
});

test("each language keeps its own choice", () => {
  const s = store();
  saveVoice(s, "ru", "Milena");
  assert.equal(savedVoice(s, "ru"), "Milena");
  assert.equal(savedVoice(s, "en"), "");
  saveVoice(s, "ru", "");
  assert.equal(savedVoice(s, "ru"), "");
  const broken = { getItem() { throw new Error(); }, setItem() { throw new Error(); } };
  saveVoice(broken, "ru", "x");
  assert.equal(savedVoice(broken, "ru"), "");
});

test("the menu names every voice and keeps a choice that is missing", () => {
  assert.deepEqual(voiceChoices(MAC, "en", ""), [["", "Best here: Samantha"], ["Samantha", "Samantha"]]);
  assert.deepEqual(voiceChoices([], "ru", "Milena"), [["", "No voice for this language"], ["Milena", "Your choice (not on this device now)"]]);
  const twins = [v("Flo", "en-US", "a"), v("Flo", "en-GB", "b")];
  assert.deepEqual(voiceChoices(twins, "en", "").slice(1), [["a", "Flo (en-US)"], ["b", "Flo (en-GB)"]]);
});
