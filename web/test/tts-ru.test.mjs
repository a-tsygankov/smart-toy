import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { gunzipSync } from "node:zlib";
import { phonemes, spokenSentences, symbolsOf } from "../public/tts-ru/phonemes.js";
import { Stress, stressFromLogits } from "../public/tts-ru/stress.js";

const read = (path) => readFileSync(new URL(path, import.meta.url));
const golden = JSON.parse(read("tts-ru-golden.json"));
const dictionary = () => new Stress(gunzipSync(read("../../toy/voices/tiny-voca-ru-frontend/stress.txt.gz")).toString("utf8"));

test("the port says every line as the Python does", () => {
  const stress = dictionary(), wrong = [];
  for (const [line, want] of golden.cases) {
    const got = [];
    for (const s of spokenSentences(line)) {
      for (const w of stress.unknownWords(s)) {
        assert.ok(golden.guessed[w], "the Python did not ask about " + w);
        stress.learn(w, golden.guessed[w]);
      }
      const p = phonemes(stress.accentuate(s));
      if (p) got.push([s, symbolsOf(p.ids).map((x, i) => (p.stress[i] ? "ˈ" : "") + x).join(" ")]);
    }
    if (JSON.stringify(got) !== JSON.stringify(want)) wrong.push({ line, got, want });
  }
  assert.deepEqual(wrong.slice(0, 8), [], wrong.length + " of " + golden.cases.length + " lines differ");
});

test("the model's answer puts the mark before the likeliest vowel", () => {
  // Rows: start, б, у, б, о, end; class 1 is "stressed".
  const row = (s) => [0, s], logits = Float32Array.from([row(0), row(9), row(1), row(9), row(3), row(0)].flat());
  assert.equal(stressFromLogits("бубо", logits, 2), "буб+о");
});
