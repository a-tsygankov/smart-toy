// Puts "+" before the stressed vowel of each Russian word, from a dictionary;
// words it does not have are asked of a small model (unknownWords, learn).
// Ported from tiny-voca-ru 0.2.3 (Apache-2.0, see NOTICE).
import { TABLES } from "./tables.js";

const S = TABLES.stress;
const VOWELS = "аеёиоуыэюя";
const CLITICS = new Set(S.CLITICS), ENCLITICS = new Set(S.ENCLITICS), PROCLITICS = new Set(S.PROCLITICS), NE_STRESSED = new Set(S.NE_STRESSED);
const PREFERRED = new Map(Object.entries(S.PREFERRED)), PATRONYMICS = new Set(S.PATRONYMICS);
const ACCENT_IDS = new Map(S.ACCENT_VOCAB.map((t, i) => [t, i]));
const ACCENT_MAX = 58;
const WORD = /[а-яё+]+(?:-[а-яё+]+)*/giu;

const fold = (w) => w.toLowerCase().replaceAll("+", "").replaceAll("ё", "е");

function implied(word) {
  if (word.includes("ё")) return word;
  const vowels = [...word].flatMap((c, i) => (VOWELS.includes(c) ? [i] : []));
  return vowels.length === 1 ? word.slice(0, vowels[0]) + "+" + word.slice(vowels[0]) : null;
}
// The marks and ё of a lower-case reading on the word as written.
function apply(word, reading) {
  let i = 0;
  return [...reading].map((c) => {
    if (c === "+") return c;
    const o = word[i++];
    return o !== o.toLowerCase() ? c.toUpperCase() : c;
  }).join("");
}
// Lower-case parts between hyphens; "" for the ones that carry no stress.
function partsOf(word) {
  const parts = word.toLowerCase().split("-");
  return parts.map((p, i) => (CLITICS.has(p) || (i && ENCLITICS.has(p)) || (i < parts.length - 1 && PROCLITICS.has(p)) ? "" : p));
}
function finish(word) {
  const lowers = partsOf(word.replaceAll("+", ""));
  return word.split("-").map((p, i) => (lowers[i] ? p.replaceAll("+ё", "ё").replaceAll("+Ё", "Ё") : p.replaceAll("+", ""))).join("-");
}

export const accentIds = (word) => [2, ...[...word].map((c) => ACCENT_IDS.get(c) ?? 1), 3];

/** logits: one row of `width` numbers for each id of accentIds(word). */
export function stressFromLogits(word, logits, width) {
  let best = -1, bestP = -1;
  [...word].forEach((c, i) => {
    if (!VOWELS.includes(c)) return;
    const row = logits.subarray((i + 1) * width, (i + 2) * width);
    let sum = 0;
    for (const x of row) sum += Math.exp(x - row[1]);
    if (1 / sum > bestP) { best = i; bestP = 1 / sum; }
  });
  return best < 0 ? word : word.slice(0, best) + "+" + word.slice(best);
}

export class Stress {
  /** text: the dictionary, a word a line, its readings separated by spaces. */
  constructor(text) {
    this.lexicon = new Map();
    this.learned = new Map();
    for (const line of text.split("\n")) {
      if (!line) continue;
      let readings = line.split(" ");
      const key = fold(readings[0]), preferred = PREFERRED.get(key);
      if (preferred && readings.includes(preferred)) readings = [preferred, ...readings.filter((r) => r !== preferred)];
      else if (preferred && PATRONYMICS.has(key)) readings = [preferred];
      this.lexicon.set(key, readings);
    }
  }

  known(part) {
    let found = this.lexicon.get(fold(part)) ?? [];
    if (part.includes("ё")) found = found.filter((r) => r.replaceAll("+", "") === part);
    return found[0] ?? implied(part) ?? this.learned.get(part) ?? null;
  }

  /** Words the dictionary does not have, for the model. */
  unknownWords(text) {
    const out = new Set();
    for (const [word] of text.matchAll(WORD)) {
      if (word.includes("+") || (word.includes("-") && this.lexicon.has(fold(word)))) continue;
      for (const part of partsOf(word)) if (part && part.length <= ACCENT_MAX && [...part].some((c) => VOWELS.includes(c)) && !this.known(part)) out.add(part);
    }
    return [...out];
  }
  learn(word, stressed) {
    if (this.learned.size > 5000) this.learned.clear();
    this.learned.set(word, stressed);
  }

  one(word) {
    if (word.includes("+")) return word;
    const full = word.includes("-") && this.lexicon.get(fold(word));
    if (full) return apply(word, full[0]);
    const lowers = partsOf(word);
    return word.split("-").map((part, i) => {
      const s = lowers[i] && this.known(lowers[i]);
      return s && fold(s) === fold(part) ? apply(part, s) : part;
    }).join("-");
  }

  accentuate(text) {
    const matches = [...text.matchAll(WORD)];
    const words = matches.map((m) => finish(this.one(m[0])));
    for (let i = 1; i < words.length; i++) {
      const before = matches[i - 1], between = text.slice(before.index + before[0].length, matches[i].index);
      if (fold(words[i - 1]) === "не" && NE_STRESSED.has(fold(words[i])) && /^\s+$/.test(between) && !(before[0] + matches[i][0]).includes("+")) {
        words[i - 1] = apply(before[0], "н+е"); // не́ был
        words[i] = words[i].replaceAll("+", "");
      }
    }
    let out = "", at = 0;
    matches.forEach((m, i) => { out += text.slice(at, m.index) + words[i]; at = m.index + m[0].length; });
    return out + text.slice(at);
  }
}
