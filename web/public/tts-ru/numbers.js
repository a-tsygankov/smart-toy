// Russian numerals in words: cardinal, ordinal, decimal, fraction.
// Ported from tiny-voca-ru 0.2.3 (Apache-2.0, see NOTICE).
import { TABLES } from "./tables.js";

const N = TABLES.numbers;
export const CASES = N.CASES;
const at = (c) => CASES.indexOf(c);
const STRESSED = new Set(N.STRESSED);

function pluralForm(n, forms) {
  if (n % 10 === 1 && n % 100 !== 11) return forms[0];
  return [2, 3, 4].includes(n % 10) && ![12, 13, 14].includes(n % 100) ? forms[1] : forms[2];
}
function iDeclension(word, c) {
  if (c === "nom" || c === "acc") return word;
  if (word === "восемь") return c === "ins" ? "восемью" : "восьми";
  return word.slice(0, -1) + (c === "ins" ? "ью" : "и");
}
function unit(n, c, gender = "m") {
  if (N.FEW[n]) {
    if (gender === "f" && (c === "nom" || c === "acc")) return n === 2 ? "две" : N.FEW[n][0];
    return N.FEW[n][at(c)];
  }
  return iDeclension(N.UNITS[n], c);
}
function tensWord(t, c) {
  if (c === "nom" || c === "acc") return N.TENS[t];
  if (t === 4) return "сорока";
  if (t === 9) return "девяноста";
  if (t === 2 || t === 3) return iDeclension(N.TENS[t], c);
  return iDeclension(N.UNITS[t], c) + (c === "ins" ? "десятью" : "десяти");
}
function hundredsWord(h, c) {
  if (c === "nom" || c === "acc") return N.HUNDREDS[h];
  if (h === 1) return "ста";
  return unit(h, c) + { gen: "сот", dat: "стам", ins: "стами", prep: "стах" }[c];
}
const div = (n, d) => [Math.floor(n / d), n % d];

function group(n, c, gender, last) {
  const words = [];
  let [hundreds, rest] = div(n, 100);
  if (hundreds) words.push(hundredsWord(hundreds, c));
  if (rest >= 20) { words.push(tensWord(Math.floor(rest / 10), c)); rest %= 10; }
  if (rest) {
    if (last && rest <= 4) words.push(last(rest, words.length > 0));
    else if (rest === 1) words.push(N.ONE[gender][at(c)]);
    else words.push(unit(rest, c, gender));
  }
  return words;
}
function split(n) {
  const parts = [];
  for (const [size, noun] of N.SCALES) if (n >= size) { const [count, rest] = div(n, size); parts.push([count, noun]); n = rest; }
  if (n) parts.push([n, null]);
  return parts;
}
function scaleNoun(count, noun, c) {
  const [singular, plural] = N.SCALE_FORMS[noun], i = at(c);
  if (c === "nom" || c === "acc") return pluralForm(count, [singular[i], singular[1], plural[1]]);
  return count % 10 === 1 && count % 100 !== 11 ? singular[i] : plural[i];
}
function scaleWords(count, noun, c, leading) {
  const words = count === 1 && leading ? [] : group(count, c, noun === "тысяча" ? "f" : "m");
  return [...words, scaleNoun(count, noun, c)];
}

export function cardinal(n, c = "nom", gender = "m", animate = false, plural = false) {
  if (n < 0) return "минус " + cardinal(-n, c, gender, animate, plural);
  if (n === 0) return N.ZERO[at(c)];
  const i = at(c), asGenitive = c === "acc" && animate;
  const last = (ones, compound) => {
    if (ones === 1) {
      const form = N.ONE[plural ? "pl" : gender];
      return asGenitive && (plural || gender === "m") ? form[1] : form[i];
    }
    if (plural) return N.COLLECTIVE[ones][asGenitive ? 1 : i];
    if (asGenitive && gender !== "n" && !compound) return N.FEW[ones][1];
    return unit(ones, c === "acc" ? "nom" : c, gender);
  };
  const words = [], parts = split(n);
  for (const [count, noun] of parts)
    words.push(...(noun ? scaleWords(count, noun, c, !words.length) : group(count, c, gender, (ones, compound) => last(ones, compound || parts.length > 1))));
  return words.join(" ");
}

function adjective(stem, c, gender, plural, animate) {
  const key = plural ? "pl" : gender, last = stem.split(" ").at(-1);
  const endings = (last === "трет" ? N.SOFT_ENDINGS : N.HARD_ENDINGS)[key];
  let i = at(c);
  if (c === "acc" && (key === "m" || key === "pl")) i = animate ? 1 : 0;
  return stem + (endings[i] === "ый" && STRESSED.has(last) ? "ой" : endings[i]);
}

/** двух(тысячный), пяти(летний); 0 < n < 1000. */
export function compoundPrefix(n) {
  const words = [];
  let [hundreds, rest] = div(n, 100);
  if (hundreds) words.push(hundreds === 1 ? "сто" : hundredsWord(hundreds, "gen"));
  if (rest >= 20) { const t = Math.floor(rest / 10); words.push(t === 9 ? "девяносто" : tensWord(t, "gen")); rest %= 10; }
  if (rest) words.push(rest === 1 ? "одно" : unit(rest, "gen"));
  return words.join("");
}
function ordinalGroup(n) {
  const [hundreds, rest] = div(n, 100);
  if (!rest) return [[], hundreds === 1 ? "сот" : hundredsWord(hundreds, "gen")];
  const words = hundreds ? [N.HUNDREDS[hundreds]] : [];
  if (rest < 20) return [words, N.ORDINAL_UNITS[rest]];
  const [tens, ones] = div(rest, 10);
  if (!ones) return [words, N.ORDINAL_TENS[tens]];
  return [[...words, N.TENS[tens]], N.ORDINAL_UNITS[ones]];
}
export function ordinal(n, c = "nom", gender = "m", plural = false, animate = false) {
  if (n === 0) return adjective("нулев", c, gender, plural, animate);
  const parts = split(n), words = [];
  for (const [count, noun] of parts.slice(0, -1)) words.push(...scaleWords(count, noun, "nom", !words.length));
  const [count, noun] = parts.at(-1);
  if (noun) {
    const stem = (count === 1 ? "" : compoundPrefix(count)) + (noun === "тысяча" ? noun.slice(0, -1) : noun) + "н";
    words.push(adjective(stem, c, gender, plural, animate));
  } else {
    const [before, stem] = ordinalGroup(count);
    words.push(...before, adjective(stem, c, gender, plural, animate));
  }
  return words.join(" ");
}
function share(stem, count, c) {
  if (count % 10 === 1 && count % 100 !== 11) return adjective(stem, c, "f", false, false);
  return adjective(stem, c === "nom" || c === "acc" ? "gen" : c, "f", true, true);
}
export function decimal(whole, part, c = "nom") {
  if (!part) return cardinal(+whole, c);
  return [cardinal(+whole, c, "f"), share("цел", +whole, c), cardinal(+part, c, "f"),
    share(ordinal(10 ** part.length).slice(0, -2), +part, c)].join(" ");
}
export const fraction = (n, d, c = "nom") => cardinal(n, c, "f") + " " + share(ordinal(d).slice(0, -2), n, c);
export const digits = (text) => [...text].map((d) => N.UNITS[+d]).join(" ");
