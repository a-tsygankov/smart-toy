// Stressed Russian spelling to phones: softening, voicing, vowel reduction.
// Ported from tiny-voca-ru 0.2.3 (Apache-2.0, see NOTICE).
import { TABLES } from "./tables.js";

const G = TABLES.g2p, Y = TABLES.symbols;
const map = (o) => new Map(Object.entries(o));
const WORDS = map(G.WORDS), NOUN_STEMS = map(G.NOUN_STEMS), ADJECTIVE_STEMS = map(G.ADJECTIVE_STEMS);
const NOUN_ENDINGS = new Set(G.NOUN_ENDINGS), ADJECTIVE_ENDINGS = new Set(G.ADJECTIVE_ENDINGS);
const KEEP_G = new Set(G.KEEP_G), NONREDUCING = new Set(G.NONREDUCING), ENCLITICS = new Set(G.ENCLITICS), PROCLITICS = new Set(G.PROCLITICS);
const VOWEL_PHONES = map(G.VOWEL_PHONES), CONSONANT_PHONES = map(G.CONSONANT_PHONES);
const CLUSTERS = G.CLUSTERS.map(([p, r]) => [new RegExp(p, "gu"), r]);
const SOFT = map(Y.SOFT), VOICED = map(Y.VOICED_PARTNER), UNVOICED = map(Y.VOICELESS_PARTNER);
const VOICELESS = new Set(Y.VOICELESS), OBSTRUENTS = new Set(Y.OBSTRUENTS), VOWELS = new Set(Y.VOWELS);
const SOFT_PHONES = new Set([...SOFT.values(), "tɕ", "ɕ", "j"]);
const isVowel = (c) => VOWEL_PHONES.has(c);
const inside = (letters, c) => c !== "" && letters.includes(c);
const HARD_E = /[бвгджзклмнпрстфхц]\+?э/;

function stem(plain) {
  for (let cut = plain.length; cut > 0; cut--) {
    const s = plain.slice(0, cut), ending = plain.slice(cut);
    if (NOUN_STEMS.has(s) && NOUN_ENDINGS.has(ending)) return NOUN_STEMS.get(s) + ending;
    if (ADJECTIVE_STEMS.has(s) && ADJECTIVE_ENDINGS.has(ending)) return ADJECTIVE_STEMS.get(s) + ending;
  }
  return null;
}
// The marks of source on target, by the number of the vowel.
function restress(source, target) {
  const marks = new Set();
  let count = 0, mark = false, out = "";
  for (const c of source) {
    if (c === "+") mark = true;
    else if (isVowel(c)) { if (mark) marks.add(count); count++; mark = false; }
  }
  count = 0;
  for (const c of target) {
    if (isVowel(c) && marks.has(count++)) out += "+";
    out += c;
  }
  return out;
}
function respell(word) {
  const plain = word.replaceAll("+", "");
  let spelled = WORDS.get(plain) || stem(plain) || plain;
  for (const [pattern, to] of CLUSTERS) spelled = spelled.replace(pattern, to);
  if (/[ое]го$/.test(spelled) && !KEEP_G.has(plain)) spelled = spelled.slice(0, -2) + "во";
  return spelled !== plain ? restress(word, spelled) : word;
}

function spell(word) {
  const letters = [];
  let stressed = new Set();
  for (const c of word) if (c === "+") stressed.add(letters.length); else letters.push(c);
  if (!stressed.size) stressed = new Set(letters.flatMap((c, i) => (c === "ё" ? [i] : [])));
  const out = [];
  const add = (phone, letter = "", context = "", isStressed = false, full = false) =>
    out.push({ phone, letter, context, stressed: isStressed, full, last: false, initial: false, finalLetter: false, loan: false, unit: 0 });
  letters.forEach((c, i) => {
    const before = letters[i - 1] ?? "", after = letters[i + 1] ?? "";
    if (CONSONANT_PHONES.has(c)) {
      const phone = CONSONANT_PHONES.get(c);
      add(SOFT.has(phone) && inside("еёиюяь", after) ? SOFT.get(phone) : phone, c);
    } else if (isVowel(c)) {
      let quality = VOWEL_PHONES.get(c), context = "";
      if (CONSONANT_PHONES.has(before)) {
        if (inside("жшц", before)) {
          context = c === "э" ? "hard" : "hush";
          if (c === "и") quality = "ɨ";
        } else context = SOFT_PHONES.has(out.at(-1).phone) ? "soft" : "hard";
      } else if (inside("яюеё", c) || (inside("ьъ", before) && inside("ио", c))) {
        add("j");
        context = "soft";
      }
      add(quality, c, context, stressed.has(i), c === "ё" && !stressed.has(i));
    }
  });
  const lastVowel = out.findLast((s) => VOWELS.has(s.phone));
  if (lastVowel) lastVowel.last = true;
  if (out.length) { out[0].initial = true; out.at(-1).finalLetter = true; }
  return out;
}

function units(word) {
  return word.toLowerCase().split("-").flatMap((part, i) => {
    const text = part.replace(/[^а-яё+]/g, "").replace(/\+(?![аеёиоуыэюя])/g, ""), key = text.replaceAll("+", "");
    return key ? [{ text, key, hyphen: i > 0, stressed: text.includes("+") || key.includes("ё") }] : [];
  });
}
// A stressed word with the unstressed little words that lean on it.
function groups(list) {
  const out = [];
  let pending = [];
  for (const u of list) {
    const host = out.at(-1)?.at(-1);
    if (u.stressed) { out.push([...pending, u]); pending = []; }
    else if (host && !pending.length && (u.hyphen || ENCLITICS.has(u.key) || (host.stressed && PROCLITICS.has(host.key)))) out.at(-1).push(u);
    else pending.push(u);
  }
  if (pending.length) { if (out.length) out.at(-1).push(...pending); else out.push(pending); }
  return out;
}
function segmentsOf(list) {
  const segments = [];
  list.forEach((u, number) => {
    const text = respell(u.text), spelled = spell(text);
    const full = NONREDUCING.has(u.key) && !u.hyphen, loan = HARD_E.test(text);
    for (const s of spelled) { s.unit = number; s.loan = loan; s.full ||= full && s.phone === "o"; }
    const first = spelled[0], before = segments.at(-1);
    if (first && VOWELS.has(first.phone) && before && !VOWELS.has(before.phone) && !SOFT_PHONES.has(before.phone)) { // к игре
      first.context = "hard";
      if (first.phone === "i") first.phone = "ɨ";
    }
    segments.push(...spelled);
  });
  return segments;
}

function velar(segments) { // легко, мягкий
  for (let i = 0; i + 1 < segments.length; i++) {
    const s = segments[i], next = segments[i + 1];
    if (["ɡ", "ɡʲ"].includes(s.phone) && ["k", "kʲ", "tɕ"].includes(next.phone) && s.unit === next.unit) s.phone = s.phone === "ɡ" ? "x" : "xʲ";
  }
}
function voicing(segments) {
  let state = "voiceless";
  for (const s of segments.toReversed()) {
    if (!OBSTRUENTS.has(s.phone)) { state = null; continue; }
    if (state) s.phone = (state === "voiceless" ? UNVOICED : VOICED).get(s.phone) ?? s.phone;
    if (s.letter !== "в") state = VOICELESS.has(s.phone) ? "voiceless" : "voiced";
  }
}
function soften(segments) { // песня, женщина
  for (let i = segments.length - 2; i >= 0; i--) {
    const s = segments[i], next = segments[i + 1];
    if (!SOFT.has(s.phone)) continue;
    if (next.phone === SOFT.get(s.phone) || (s.unit === next.unit && (
      (s.phone === "n" && ["tɕ", "ɕ"].includes(next.phone)) ||
      (["s", "z"].includes(s.phone) && ["tʲ", "dʲ", "nʲ"].includes(next.phone) && !s.initial && !s.loan)))) s.phone = SOFT.get(s.phone);
  }
}
function merge(segments) {
  const out = [];
  for (const s of segments) {
    const before = out.at(-1), a = before?.phone, b = s.phone;
    const hiss = ["s", "sʲ"].includes(a), buzz = ["z", "zʲ"].includes(a), sh = hiss || a === "ʂ";
    if (!before || VOWELS.has(a) || VOWELS.has(b)) out.push(s);
    else if (before.unit === s.unit) {
      if (a === b) continue;
      if ((sh && ["tɕ", "ɕ"].includes(b)) || (hiss && b === "ʂ") || (buzz && b === "ʐ") || (["t", "tʲ", "d", "dʲ"].includes(a) && ["ts", "tɕ"].includes(b)))
        before.phone = b === "tɕ" && sh ? "ɕ" : b;
      else out.push(s);
    } else {
      if ((hiss && b === "ʂ") || (buzz && b === "ʐ") || (sh && b === "ɕ")) before.phone = b;
      else if (sh && b === "tɕ") before.phone = "ɕ";
      out.push(s);
    }
  }
  return out;
}
function reduced(s, position, beforeSoft, beforeFinalJe) {
  const quality = s.phone, context = s.context;
  if (["u", "i", "ɨ"].includes(quality)) return quality;
  if (quality === "e" && position === "post" && ((s.finalLetter && context === "hush") || (beforeFinalJe && ["soft", "hush"].includes(context)))) return "ə";
  if (context === "soft") return quality === "a" && position === "post" && s.last && !beforeSoft ? "ə" : "i";
  if (quality === "e") return context === "" || context === "hard" ? "e" : "ɨ";
  return position === "pre1" || (position === "pre" && context === "") ? "ɐ" : "ə";
}
function reduce(segments) {
  const vowels = segments.flatMap((s, i) => (VOWELS.has(s.phone) ? [i] : []));
  const stress = vowels.find((i) => segments[i].stressed);
  if (stress === undefined) return;
  vowels.forEach((i, k) => {
    const s = segments[i], next = segments[i + 1], after = segments[i + 2];
    if (s.stressed || s.full) return;
    const position = i > stress ? "post" : vowels[k + 1] === stress ? "pre1" : "pre";
    const beforeFinalJe = !!after && next.phone === "j" && after.finalLetter && after.letter === "е" && after.unit === s.unit;
    s.phone = reduced(s, position, SOFT_PHONES.has(next?.phone), beforeFinalJe);
  });
}

/** Stressed words of one phrase -> phonetic words of [phone, stressed]. */
export function phrasePhones(words) {
  const out = [];
  for (const group of groups(words.flatMap(units))) {
    let segments = segmentsOf(group);
    velar(segments);
    voicing(segments);
    soften(segments);
    segments = merge(segments);
    reduce(segments);
    if (segments.length) out.push(segments.map((s) => [s.phone, s.stressed ? 1 : 0]));
  }
  return out;
}
