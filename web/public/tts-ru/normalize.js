// Written Russian in spoken words: numbers, dates, times, units,
// abbreviations and Latin words.
// Ported from tiny-voca-ru 0.2.3 (Apache-2.0, see NOTICE), pass by pass.
import { TABLES } from "./tables.js";
import * as numbers from "./numbers.js";
import { escape, rx, sub } from "./regex.js";

const T = TABLES.normalize;
const { CASES } = numbers;
const map = (o) => new Map(Object.entries(o));
const L = "а-яёА-ЯЁ", UP = "А-ЯЁ", V = "аеёиоуыэюяАЕЁИОУЫЭЮЯ", NUM = String.raw`\d+(?:,\d+)?`;
const r = String.raw;
const NOUNS = map(T.NOUNS), STRESSED = map(T.STRESSED), FORMS = map(T.FORMS), NUMERAL_STRESS = map(T.NUMERAL_STRESS);
const UNITS = map(T.UNITS), SCALES = map(T.SCALES), CENTS = map(T.CENTS), DOTTED = new Set(T.DOTTED), BARE = new Set(T.BARE);
const PREPOSITIONS = map(T.PREPOSITIONS), LOCATIVE = map(T.LOCATIVE_PREPOSITIONS), YEAR = map(T.YEAR_PREPOSITIONS), DATE = map(T.DATE_PREPOSITIONS);
const ORDINAL_ENDINGS = map(T.ORDINAL_ENDINGS), CARDINAL_ENDINGS = new Set(T.CARDINAL_ENDINGS);
const LATIN_WORDS = map(T.LATIN_WORDS), ACRONYM_WORDS = new Set(T.ACRONYM_WORDS);

const plainWord = (w) => w.toLowerCase().replaceAll("+", "");
const caseAt = (c) => CASES.indexOf(c);
const marked = (say) => (...args) => say(...args).split(" ").map((w) => NUMERAL_STRESS.get(w) ?? w).join(" ");
const cardinal = marked(numbers.cardinal), ordinal = marked(numbers.ordinal), decimal = marked(numbers.decimal), fraction = marked(numbers.fraction);
const { digits, compoundPrefix } = numbers;
const isNumber = (v) => typeof v === "number";
const oneOf = (list) => [...list].sort((a, b) => b.length - a.length).map(escape).join("|");
// 21, 31 … not 11; 2-4, 22-24 … not 12-14
const isOne = (n) => n % 10 === 1 && n % 100 !== 11;
const isFew = (n) => [2, 3, 4].includes(n % 10) && ![12, 13, 14].includes(n % 100);

// ------------------------------------------------------------------ clean up
const QUOTES = map(T.QUOTES);
export function unify(text) {
  return [...text.normalize("NFC")].map((c) => QUOTES.get(c) ?? c).join("")
    .replace(/([аеёиоуыэюяАЕЁИОУЫЭЮЯ])[\u0301\u0300]/g, "+$1")
    .replace(/[\u00c0-\u024f]/g, (c) => c.normalize("NFD")[0])
    .replace(/[\u0300-\u036f]/g, "")
    .replace(/\.{3,}/g, "…");
}
function tidy(text) {
  return text.replace(/-{2,}|–/g, "—")
    .replace(/(?<![а-яёА-ЯЁ+])-|-(?![а-яёА-ЯЁ+])/g, " — ")
    .replace(/[^\sа-яёА-ЯЁ+\-,.?!;:"'()—…]/gu, " ")
    .replace(/(?<=\S)—/g, " —").replace(/—(?=\S)/g, "— ")
    .replace(/(?<=[?!])\.\.(?!\.)/g, "").replace(/(?<!\.)\.\.(?!\.)/g, ".")
    .replace(/\s+/g, " ").trim();
}

// ------------------------------------------------------------------ helpers
const SENTENCE_END = rx(`^(?:\\s*$|\\s+[${UP}A-Z"(—])`, "u");
const sentenceEnd = (text, end) => SENTENCE_END.test(text.slice(end));
const BEFORE = rx(r`(?:^|(?<=[\s("]))(\p{L}[\w+-]*)\s+$`, "u");
function preposition(text, start) {
  let head = text.slice(0, start);
  for (;;) {
    const m = BEFORE.exec(head);
    if (!m) return "";
    const word = plainWord(m[1]);
    if (word !== "минус" && word !== "плюс") return PREPOSITIONS.has(word) ? word : "";
    head = head.slice(0, m.index);
  }
}
const casesOf = (p, table) => table?.get(p) ?? PREPOSITIONS.get(p) ?? ["nom"];
function nextWord(text, end) {
  const re = /\s+([а-яёА-ЯЁ+]+)/uy;
  re.lastIndex = end;
  return re.exec(text);
}
const wordBefore = (text, start) => /([а-яёА-ЯЁ]+)\s+$/u.exec(text.slice(0, start))?.[1];
function restress(word, stressed) {
  if (word.includes("+") || plainWord(stressed) !== word.toLowerCase()) return word;
  let i = 0;
  return [...stressed].map((c) => (c === "+" ? c : word[i++])).join("");
}
/** A noun after a count: a number, or a string for a decimal. */
function nounForm(lemma, count, c, stressed = false) {
  const [gender, animate, singular, plural, few] = (stressed ? STRESSED : NOUNS).get(lemma), i = caseAt(c);
  if (!isNumber(count)) return gender === "p" ? plural[1] : singular[1];
  const direct = c === "nom" || c === "acc";
  if (count && count % 1000 === 0) return plural[1];
  if (gender === "p") return isOne(count) || !direct ? plural[i] : plural[1];
  if (!direct || isOne(count)) return isOne(count) ? singular[i] : plural[i];
  if (isFew(count)) return c === "acc" && animate && count < 5 ? plural[1] : few;
  return plural[1];
}
function say(count, lemma, c) {
  if (!isNumber(count)) { const [whole, part = ""] = count.split(","); return decimal(whole, part, c); }
  const [gender, animate] = lemma ? NOUNS.get(lemma) : ["m", false];
  return gender === "p" ? cardinal(count, c, "m", animate, true) : cardinal(count, c, gender, animate);
}
const countCase = (count, lemma, word, cases) => [...cases, ...CASES].find((c) => nounForm(lemma, count, c) === word) ?? null;
const value = (text) => (text.includes(",") ? text : +text);
function amount(v, lemma, c, scale) {
  if (scale) return `${say(v, scale, c)} ${nounForm(scale, v, c, true)}` + (lemma ? " " + STRESSED.get(lemma)[3][1] : "");
  return lemma ? `${say(v, lemma, c)} ${nounForm(lemma, v, c, true)}` : say(v, null, c);
}
const numberWords = (v) => ((v.length > 1 && v[0] === "0") || v.length > 15 ? digits(v) : cardinal(+v));

// ------------------------------------------------------------------ passes
const PHONE = r`[\s-]?\(?\d{3}\)?[\s-]?\d{3}[\s-]?\d{2}[\s-]?\d{2}`;
const PHONES = [rx(r`(?<![\d+])(?:\+\d{1,3}|8)${PHONE}(?!\d)`), rx(r`(?<![\d+])(?:\+7|8)\d{10}(?!\d)`), rx(r`(?<![\d.,:-])\d{3}-\d{2}-\d{2}(?![\d-])`)];
function phones(text) {
  const one = (m) => {
    let list = m[0].match(/\d+/g);
    if (list.length === 1) { const w = list[0]; list = [w.slice(0, -10), w.slice(-10, -7), w.slice(-7, -4), w.slice(-4, -2), w.slice(-2)]; }
    const words = m[0][0] === "+" ? ["плюс"] : [];
    for (const g of list) {
      const rest = g.replace(/^0+/, "");
      for (let i = rest.length; i < g.length; i++) words.push("ноль");
      if (rest) words.push(cardinal(+g));
    }
    return words.join(" ");
  };
  return PHONES.reduce((t, re) => sub(re, t, one), text);
}

const groupsOf = (text) => text
  .replace(/(?<![\d,.])\d{1,3}(?: \d{3})+(?![\d,]|\.\d)/g, (m) => m.replaceAll(" ", ""))
  .replace(/(?<![\d,.])\d{1,3}(?:\.\d{3}){2,}(?![\d,]|\.\d)/g, (m) => m.replaceAll(".", ""))
  .replace(/(?<![\d.])\d+(?:\.\d+){2,}(?!\d|\.\d)/g, (m) => m.split(".").map(numberWords).join(" точка "))
  .replace(/(?<![\d,.])(\d+)\.(\d+)(?!\d|\.\d)/g, "$1,$2");

const MONTHS = T.MONTHS.join("|"), TODAY = new Set(T.TODAY);
const YEAR_PART = r`(?P<y>\d{4})(?!\d)(?:\s*(?P<g>г\.|года\b))?`;
const DATES = {
  numeric: rx(r`(?<![\d.])(?P<d>\d{1,2})\.(?P<m>\d{1,2})\.${YEAR_PART}`),
  iso: rx(r`(?<![\d-])(?P<y>\d{4})-(?P<m>\d{2})-(?P<d>\d{2})(?![\d-])`),
  from: rx(r`\b(?P<p>[сС]о?|[оО]т)\s+(?P<d>\d{1,2})(?=\s+(?:по|до)\s+\d{1,2}(?:-[а-я]+)?\s+(?:${MONTHS})\b)`),
  written: rx(r`(?<![\d,.])(?P<d>\d{1,2})(?:-(?P<s>го|е|ое|ого|му|ому|м|ом))?(?:\s?[-–—]\s?(?P<d2>\d{1,2})(?:-[а-я]+)?)?\s+(?P<month>${MONTHS})\b(?:\s+${YEAR_PART})?`),
  month: rx(r`(?P<month>\b${T.MONTH_ANY})\s+${YEAR_PART}`),
};
function dates(text) {
  const dayCase = (m, ending) => {
    const p = preposition(m.input, m.index), before = wordBefore(m.input, m.index);
    if (!p && before && TODAY.has(before.toLowerCase())) return "nom";
    const cases = p ? casesOf(p, DATE) : ["gen"];
    const readings = (ORDINAL_ENDINGS.get(ending ?? "") ?? []).filter(([, g]) => g === "m" || g === "n").map(([c]) => c);
    return cases.find((c) => readings.includes(c)) ?? readings[0] ?? cases[0];
  };
  const yearWords = (m) => (m.g.y ? ` ${ordinal(+m.g.y, "gen")} года${m.g.g === "г." && sentenceEnd(m.input, m.end) ? "." : ""}` : "");
  const numeric = (m) => {
    const day = +m.g.d, month = +m.g.m;
    if (!(day >= 1 && day <= 31 && month >= 1 && month <= 12)) return m[0];
    return `${ordinal(day, dayCase(m), "n")} ${T.MONTHS[month - 1]}${yearWords(m)}`;
  };
  text = sub(DATES.iso, sub(DATES.numeric, text, numeric), numeric);
  text = sub(DATES.from, text, (m) => (+m.g.d >= 1 && +m.g.d <= 31 ? `${m.g.p} ${ordinal(+m.g.d, "gen", "n")}` : m[0]));
  text = sub(DATES.written, text, (m) => {
    const c = dayCase(m, m.g.s);
    return [m.g.d, m.g.d2].filter(Boolean).map((d) => ordinal(+d, c, "n")).join(" — ") + ` ${m.g.month}${yearWords(m)}`;
  });
  return sub(DATES.month, text, (m) => m.g.month + yearWords(m));
}

const TIME = rx(r`(?<![\d:.,])(?P<h>\d{1,2}):(?P<m>\d{2})(?::(?P<s>\d{2}))?(?![\d:])`);
const times = (text) => sub(TIME, text, (m) => {
  const hour = +m.g.h, minute = m.g.m, second = m.g.s;
  if (hour > 24 || +minute > 59 || (second && +second > 59)) return m[0];
  const c = casesOf(preposition(m.input, m.index))[0];
  if (minute === "00" && !second) return `${cardinal(hour, c)} ${nounForm("час", hour, c, true)}`;
  const words = [cardinal(hour, c)];
  for (const part of [minute, second]) if (part) {
    if (part[0] === "0") words.push("ноль");
    words.push(cardinal(+part, c === "acc" ? "nom" : c, "f"));
  }
  return words.join(" ");
});

const NOT_NOUNS = new Set(T.NOT_NOUNS);
const AFTER_NOUN = rx(`(?<![\\w+-])([${L}+]{3,})[ \\t]+$`, "u");
function afterNoun(text, start) {
  const word = AFTER_NOUN.exec(text.slice(0, start))?.[1];
  return !!word && !NOT_NOUNS.has(plainWord(word)) && !T.VERB_ENDINGS.some((e) => plainWord(word).endsWith(e));
}
const GOD = NOUNS.get("год"), GOD_S = STRESSED.get("год");
const GOD_FORMS = oneOf(new Set([...GOD[2], ...GOD[3]].filter((w) => w !== "лет")));
const YEARS_FROM = rx(r`\b(?P<p>[сС]о?|[оО]т)\s+(?P<y>\d{3,4})(?=\s+(?:по|до)\s+\d{3,4}\s*(?:гг?\.|(?:${GOD_FORMS})\b))`);
const YEARS = rx(r`(?<![\d,.])(?P<y>\d{3,4})(?:\s?[-–—]\s?(?P<y2>\d{3,4}))?(?P<suf>-[а-яё]+)?\s*(?P<noun>гг\.|г\.|(?:${GOD_FORMS})\b)`);
// The case of a noun written in full, and the noun with its stress.
function caseOfForm(noun, plain, stressed, p) {
  const options = CASES.filter((c) => plain[caseAt(c)] === noun);
  const c = casesOf(p, YEAR).find((x) => options.includes(x)) ?? options[0];
  return [c, restress(noun, stressed[caseAt(c)])];
}
function years(text) {
  text = sub(YEARS_FROM, text, (m) => `${m.g.p} ${ordinal(+m.g.y, "gen")}`);
  return sub(YEARS, text, (m) => {
    const noun = m.g.noun, p = preposition(m.input, m.index), many = noun === "гг." || GOD[3].includes(noun);
    const stressed = many ? GOD_S[3] : GOD_S[2];
    let c, word;
    if (noun === "г." || noun === "гг.") {
      c = p ? casesOf(p, YEAR)[0] : afterNoun(m.input, m.index) ? "gen" : "nom";
      word = stressed[caseAt(c)].replaceAll("л+ет", "год+ов");
      if (sentenceEnd(m.input, m.end)) word += ".";
    } else [c, word] = caseOfForm(noun, many ? GOD[3] : GOD[2], stressed, p);
    return [m.g.y, m.g.y2].filter(Boolean).map((y) => ordinal(+y, c, "m", !!m.g.suf && many)).join(" — ") + " " + word;
  });
}

const ROMAN = [[1000, "M"], [900, "CM"], [500, "D"], [400, "CD"], [100, "C"], [90, "XC"], [50, "L"], [40, "XL"], [10, "X"], [9, "IX"], [5, "V"], [4, "IV"], [1, "I"]];
const ROMAN_VALUE = { I: 1, V: 5, X: 10, L: 50, C: 100, D: 500, M: 1000 };
function roman(token) {
  token = token.replaceAll("Х", "X"); // the Cyrillic letter
  let total = 0, previous = 0, n, back = "";
  for (const c of [...token].reverse()) { const v = ROMAN_VALUE[c]; total += v < previous ? -v : v; previous = Math.max(previous, v); }
  n = total;
  for (const [v, s] of ROMAN) while (n >= v) { back += s; n -= v; }
  return total > 0 && total < 4000 && back === token ? total : null;
}
const VEK = NOUNS.get("век"), VEK_S = STRESSED.get("век");
const CENTURY = rx(r`(?<![\w-])(?P<n>[IVXLCХ]+)(?:\s?[-–—]\s?(?P<n2>[IVXLCХ]+))?\s+(?P<noun>вв\.|в\.|(?:${oneOf(new Set([...VEK[2], ...VEK[3]]))})\b)`);
const NAMED = rx(r`(?P<name>\b[${UP}]?[а-яё]{2,})[ \t]+(?P<n>[IVX]+)\b(?![\w-])`);
function romans(text) {
  text = sub(CENTURY, text, (m) => {
    const noun = m.g.noun, p = preposition(m.input, m.index);
    let c, word;
    if (noun === "в." || noun === "вв.") {
      c = casesOf(p, YEAR)[0];
      word = VEK_S[noun === "вв." ? 3 : 2][caseAt(c)] + (sentenceEnd(m.input, m.end) ? "." : "");
    } else {
      const k = VEK[2].includes(noun) ? 2 : 3;
      [c, word] = caseOfForm(noun, VEK[k], VEK_S[k], p);
    }
    const values = [m.g.n, m.g.n2].filter(Boolean).map(roman);
    return values.includes(null) ? m[0] : values.map((v) => ordinal(v, c)).join(" — ") + " " + word;
  });
  return sub(NAMED, text, (m) => {
    let word = m.g.name, gender, c;
    const v = roman(m.g.n), plain = plainWord(word), lemma = FORMS.get(plain);
    if (v === null || !(lemma || word[0] !== word[0].toLowerCase())) return m[0];
    if (lemma) { // глава IV
      gender = NOUNS.get(lemma)[0];
      c = CASES.find((x) => NOUNS.get(lemma)[2][caseAt(x)] === plain) ?? "nom";
      word = restress(word, STRESSED.get(lemma)[2][caseAt(c)]);
    } else { // Пётр I
      gender = T.QUEENS.some((q) => plain.startsWith(q)) ? "f" : "m";
      const byEnding = T.NAME_ENDINGS[gender].find(([e]) => plain.endsWith(e))?.[1] ?? ["nom"];
      c = casesOf(preposition(m.input, m.index)).find((x) => byEnding.includes(x)) ?? byEnding[0];
    }
    return `${word} ${ordinal(v, c, gender)}`;
  });
}

const SENTENCE_FINAL = new Set(T.SENTENCE_FINAL);
const ABBREVIATIONS = T.ABBREVIATIONS.map(([p, long]) => [rx(r`(?<![\w.])(?:${p}|${p[0].toUpperCase() + p.slice(1)})`), long]);
const abbreviations = (text) => ABBREVIATIONS.reduce((t, [re, long]) => sub(re, t, (m) => {
  if (/\d\s?$/.test(m.input.slice(0, m.index))) return m[0]; // 75 см. is a unit
  return long + (SENTENCE_FINAL.has(long) && sentenceEnd(m.input, m.end) ? "." : "");
}), text);

const FOLLOWS = { name: `(?=\\s*[${UP}])`, number: r`(?=\s*\d)`, any: r`(?=\s*\S)` };
const PLACES = T.PLACES.map(([p, lemma, follows]) => [rx(r`(?<![\w.-])${p}${FOLLOWS[follows]}`), lemma]);
const places = (text) => PLACES.reduce((t, [re, lemma]) => sub(re, t, (m) => {
  if (/\d\s*$/.test(m.input.slice(0, m.index))) return m[0];
  return STRESSED.get(lemma)[2][caseAt(casesOf(preposition(m.input, m.index), LOCATIVE)[0])];
}), text);

const LEADING_MONEY = rx(r`(?P<c>[$€£₽¥₴])\s?(?P<n>${NUM})(?:\s?(?P<s>тыс\.|млн|млрд|трлн))?`);
const signs = (text) => sub(LEADING_MONEY, text
  .replace(/(?:(?<=[\s("])|^)[-–](?=\d)/g, "минус ")
  .replace(/(?:(?<=[\s("])|^)\+(?=\d)/g, "плюс ")
  .replace(/(?<=[A-Za-zа-яёА-ЯЁ\d)+])\+(?=\d)/g, " плюс ")
  .replace(/[~≈]\s?(?=\d)/g, "около ")
  .replace(/(?<=\d)\s?[×xхX*]\s?(?=\d)/g, " на "), (m) => `${m.g.n}${m.g.s ? " " + m.g.s : ""} ${m.g.c}`);

const fractions = (text) => sub(/(?<![\d/,])(\d+)\/(\d+)(?![\d/])/g, text, (m) => {
  const n = +m[1], d = +m[2], before = wordBefore(m.input, m.index);
  if (n > 0 && n < d && d <= 100 && !(before && FORMS.has(plainWord(before)))) return fraction(n, d, casesOf(preposition(m.input, m.index))[0]);
  return `${m[1]} дробь ${m[2]}`;
});
const powers = (text) => text.replace(/(?<![\d,])(\d+)\s?\^\s?(\d+)(?!\d)/g, "$1 в степени $2");

// ------------------------------------------------------------------ numbers with their nouns
const countingCase = (p, v) => (p === "по" ? (isNumber(v) && isOne(v) ? "dat" : "acc") : casesOf(p)[0]);

function ordinalAgreeing(n, lemma, word, cases) {
  const [gender, animate, singular, plural] = NOUNS.get(lemma), s = STRESSED.get(lemma);
  for (const [stressed, forms, many] of [[s[2], singular, gender === "p"], [s[3], plural, true]])
    for (const c of [...cases, ...CASES]) if (forms[caseAt(c)] === word) return [ordinal(n, c, many ? "m" : gender, many, animate), stressed[caseAt(c)]];
  return [ordinal(n, cases[0]), null];
}
function cardinalEnding(n, ending, p, word) {
  if (ending === "х") return isFew(n);
  if (ending === "м") return p === "к" || p === "ко";
  if (ending === "ю") return ["с", "со", "между", "над", "перед"].includes(p) || /(?:ами|ями|ьми)$/.test(word);
  return true;
}
function suffixed(n, ending, lemma, word, p) {
  const cases = casesOf(p);
  if (!ORDINAL_ENDINGS.has(ending) && !CARDINAL_ENDINGS.has(ending)) {
    const prefix = n > 0 && n < 1000 ? compoundPrefix(n) : numbers.cardinal(n, "gen") + " ";
    let overlap = ending.length;
    while (overlap && !prefix.endsWith(ending.slice(0, overlap))) overlap--;
    return [prefix + ending.slice(overlap), null]; // 5-летний
  }
  let [gender, animate] = lemma ? NOUNS.get(lemma) : ["m", false];
  if (gender === "p") gender = "m";
  if (CARDINAL_ENDINGS.has(ending) && cardinalEnding(n, ending, p, word)) {
    const nounCases = lemma ? CASES.filter((c) => nounForm(lemma, n, c) === word) : [];
    for (const c of [...nounCases, ...cases, "gen", "dat", "prep", "ins"])
      if (c !== "nom" && c !== "acc" && numbers.cardinal(n, c, gender).endsWith(ending))
        return [cardinal(n, c, gender, animate), nounCases.includes(c) ? nounForm(lemma, n, c, true) : null];
  }
  const readings = ORDINAL_ENDINGS.get(ending);
  if (!readings) return [cardinal(n), null];
  if (lemma) {
    const [own, alive, singular, plural] = NOUNS.get(lemma), s = STRESSED.get(lemma);
    for (const [c, reading] of readings)
      for (const [stressed, many, forms] of [[s[2], false, singular], [s[3], true, plural]]) {
        const mine = many ? "pl" : own;
        const fits = reading.replace(/\*+$/, "") === mine || (reading === "m" && mine === "n" && c !== "nom" && c !== "acc");
        if (fits && forms[caseAt(c)] === word && (alive || !reading.endsWith("*"))) return [ordinal(n, c, many ? "m" : own, many, alive), stressed[caseAt(c)]];
      }
  }
  let list = readings.filter(([, g]) => !g.endsWith("*"));
  if (["е", "ое", "ье"].includes(ending) && !lemma && n % 10 === 0 && n >= 20) list = list.filter(([, g]) => g === "pl"); // 90-е
  let found;
  for (const c of cases) if ((found = list.find(([x]) => x === c))) break;
  const [c, reading] = found ?? list[0];
  return [ordinal(n, c, reading === "pl" ? "m" : reading, reading === "pl"), null];
}
function unknownNoun(word, count, cases) {
  if (word.length < 4 || !isNumber(count)) return [null, "m"];
  if (isOne(count)) {
    if (cases.includes("ins")) for (const [e, gender] of T.SINGULAR_INSTRUMENTAL) if (word.endsWith(e)) return ["ins", gender];
    return [null, word.endsWith("о") ? "n" : "m"];
  }
  for (const [e, c] of T.OBLIQUE_PLURAL) if (word.endsWith(e)) return [c, "m"];
  if (isFew(count)) {
    if (/[оеё]в$/.test(word)) return ["gen", "m"];
    if (/[ыи]$/.test(word)) return [null, "f"];
  }
  return [null, "m"];
}
function bareNumber(text, written, values, p, end) {
  const word = plainWord(nextWord(text, end)?.[1] ?? ""), lemma = FORMS.get(word), last = values.at(-1), cases = casesOf(p);
  const whole = values.length === 1 && isNumber(last);
  if (!lemma) {
    if ((p === "в" || p === "во") && whole && last >= 1800 && last <= 2099 && !/^\s*\d/.test(text.slice(end))) return [ordinal(last, "prep"), null];
    if (whole && (written.length > 15 || (written.length > 1 && written[0] === "0"))) return [digits(written), null];
    const [c, gender] = unknownNoun(word, last, cases);
    return [values.map((v) => (c && isNumber(v) ? cardinal(v, c, gender)
      : gender === "m" || !isNumber(v) ? say(v, null, countingCase(p, v)) : cardinal(v, countingCase(p, v), gender))).join(" — "), null];
  }
  if ((lemma === "век" || lemma === "число") && isNumber(last)) {
    const said = values.filter(isNumber).map((v) => ordinalAgreeing(v, lemma, word, cases));
    return [said.map(([w]) => w).join(" — "), said.at(-1)[1]];
  }
  const c = countCase(last, lemma, word, [countingCase(p, last), ...cases]);
  if (c === null) return whole ? ordinalAgreeing(last, lemma, word, cases) : [values.map((v) => say(v, lemma, cases[0])).join(" — "), null];
  return [values.map((v) => say(v, lemma, c)).join(" — "), nounForm(lemma, last, c, true)];
}
function withNoun(text, end, [said, noun]) {
  const m = noun ? nextWord(text, end) : null;
  if (!m) return [said, end];
  const from = m.index + m[0].length - m[1].length;
  return [said + text.slice(end, from) + restress(m[1], noun), m.index + m[0].length];
}
const QUANTITY = rx(r`(?<![\d,])(?P<n>${NUM})(?:\s?[-–—]\s?(?P<n2>${NUM}))?(?:-(?P<suf>[а-яё]+))?`
  + `(?:\\s?(?P<scale>${[...SCALES.keys()].join("|")})\\.?(?![${L}]))?`
  + `(?:\\s?(?P<unit>${oneOf([...UNITS.keys()].filter((u) => !BARE.has(u)))})(?P<dot>\\.)?(?![${L}A-Za-z])`
  + `|\\s(?P<bare>${[...BARE].join("|")})(?=\\s*(?:[,.?!;:"'()—…]|$)))?`);
function quantity(m) {
  const { n, n2, suf, dot } = m.g, src = m.input, end = m.end;
  const unit = m.g.unit || m.g.bare, scale = m.g.scale && SCALES.get(m.g.scale);
  const values = (n2 ? [n, n2] : [n]).map(value), p = preposition(src, m.index);
  if (suf && !unit && !scale) {
    if (!values.every(isNumber)) return [m[0], end];
    const word = plainWord(nextWord(src, end)?.[1] ?? ""), said = values.map((v) => suffixed(v, suf, FORMS.get(word), word, p));
    return withNoun(src, end, [said.map(([w]) => w).join(" — "), said.at(-1)[1]]);
  }
  if (!unit && !scale) return withNoun(src, end, bareNumber(src, n, values, p, end));
  const [lemma, tail] = unit ? UNITS.get(unit) : [null, ""];
  let c = scale ? casesOf(p)[0] : countingCase(p, values.at(-1));
  const after = src.slice(end);
  if ((p === "в" || p === "во") && ((["километр", "метр"].includes(lemma) && /^\s+от(?![\p{L}\p{N}_])/u.test(after)) || (lemma === "процент" && /^\s+случа/.test(after)))) c = "prep";
  const stop = dot && (!DOTTED.has(unit) || sentenceEnd(src, end)) ? "." : "", more = tail ? " " + tail : "";
  const cents = lemma && CENTS.get(lemma);
  if (cents && !scale && values.length === 1 && !isNumber(values[0])) { // 12,50 руб.
    const [whole, part] = values[0].split(",");
    if (part.length === 2) {
      const words = amount(+part, cents, c);
      return [(+whole ? `${amount(+whole, lemma, c)}${more} ${words}` : words) + stop, end];
    }
  }
  const words = values.slice(0, -1).map((v) => say(v, scale || lemma, c) + (scale ? " " + nounForm(scale, v, c, true) : ""));
  words.push(amount(values.at(-1), lemma, c, scale));
  return [words.join(" — ") + more + stop, end];
}
function quantities(text) {
  let out = "", done = 0;
  for (const m of text.matchAll(QUANTITY)) {
    m.end = m.index + m[0].length;
    m.g = m.groups;
    const [said, end] = quantity(m);
    out += text.slice(done, m.index) + said;
    done = end;
  }
  return out + text.slice(done);
}

const STANDALONE = [["тыс.", "тысяча"], ["млн", "миллион"], ["млрд", "миллиард"], ["трлн", "триллион"], ["руб.", "рубль"], ["коп.", "копейка"], ["км", "километр"], ["кг", "килограмм"]]
  .map(([short, lemma]) => [rx(r`(?<![\w.])${escape(short)}(?![\w])`), STRESSED.get(lemma)[3][1], short.endsWith(".")]);
const standalone = (text) => STANDALONE.reduce((t, [re, long, dot]) => sub(re, t, (m) => long + (dot && sentenceEnd(m.input, m.end) ? "." : "")), text);

// ------------------------------------------------------------------ letters
const ACRONYM = rx(`(?<![\\w+])(?P<a>[${UP}]{2,})(?P<s>[а-яё]+)?(?![\\w+])`);
const CAPS_BEFORE = rx(`(?<![\\w+])([${UP}]+)\\s+$`, "u"), CAPS_AFTER = rx(`^\\s+([${UP}]+)(?![\\w+])`, "u");
const NO_VOWEL = new RegExp(`[^${V}]{3}`);
function wordLike(token) {
  const vowels = [...token].filter((c) => V.includes(c)).length;
  if (token.length >= 5) return vowels / token.length >= 0.25;
  return token.length === 4 && vowels > 0 && !NO_VOWEL.test(token);
}
const acronyms = (text) => sub(ACRONYM, text, (m) => {
  const token = m.g.a, suffix = m.g.s ?? "", key = token.toLowerCase();
  const near = [CAPS_BEFORE.exec(m.input.slice(0, m.index)), CAPS_AFTER.exec(m.input.slice(m.end))];
  const shouting = near.some((n) => n && wordLike(n[1]) && !ACRONYM_WORDS.has(n[1].toLowerCase()));
  if (ACRONYM_WORDS.has(key) || wordLike(token) || (shouting && !suffix)) return key + suffix;
  return [...key].map((c) => T.LETTERS[c]).join(" ") + (suffix && " " + suffix);
});

function transliterate(word) {
  const has = (list, c) => c !== undefined && list.includes(c), hasVowel = /[aeiouy]/.test(word), n = word.length;
  let out = "", i = 0;
  const put = (s, step) => { out += s; i += step; };
  while (i < n) {
    const c = word[i], next = word[i + 1];
    if (i === 0 && /^(?:kn|wr)/.test(word)) { put(c === "k" ? "н" : "р", 2); continue; }
    if (i === n - 1 && c === "e" && (
      (n > 4 && !has("aeiouy", word[i - 1])) || (n === 4 && word[1] === "u" && !has("aeiouyr", word[2])) ||
      (n === 3 && word[0] === "u" && !has("aeiouyr", word[1])) || (n === 4 && word.endsWith("dge")))) break;
    if (word.startsWith("ation", i) && !word.startsWith("ational", i)) { put("ейшн", 5); continue; }
    if (word.startsWith("ssion", i)) { put("шн", 5); continue; }
    if (word.startsWith("sion", i)) { put(i > 0 && has("aeiouy", word[i - 1]) ? "жн" : "шн", 4); continue; }
    if (word.startsWith("dg", i) && has("eiy", word[i + 2])) { put("дж", 2); continue; }
    if (c === "c" && has("eiy", next)) { put("с", 1); continue; }
    if (c === "y" && i === 0 && has("aeiou", next)) { put("й", 1); continue; }
    if (c === "e" && i === 0 && !/^e[eawy]/.test(word)) { put("э", 1); continue; }
    if (c === "e" && word.startsWith("ation", i + 1) && !word.startsWith("ational", i + 1)) { put("и", 1); continue; }
    if (c === "u" && (i === 0 || !has("aeiouyrlj", word[i - 1])) && i + 2 < n && !has("aeiouyr", next) && has("aeiouy", word[i + 2])) { put("ю", 1); continue; }
    if (hasVowel && c === next && "bdfglmnprst".includes(c) && !(c === "s" && word[i + 2] === "h")) { put(T.LATIN_RULES.find(([l]) => l === c)?.[1] ?? "", 2); continue; }
    const rule = T.LATIN_RULES.find(([l]) => word.startsWith(l, i));
    put(rule?.[1] ?? "", rule?.[0].length ?? 1);
  }
  return out;
}
const LATIN = rx(r`(?<![\w])[A-Za-z]+(?:[-'][A-Za-z]+)*(?![\w])`);
function latin(text) {
  const one = (token) => {
    const key = token.toLowerCase();
    if (LATIN_WORDS.has(key)) return LATIN_WORDS.get(key);
    return token.length <= 5 && token && token === token.toUpperCase() ? [...key].map((c) => T.LATIN_LETTERS[c]).join(" ") : transliterate(key);
  };
  return text.replace(/(?<=[A-Za-z])\.(?=[A-Za-z])/g, " точка ")
    .replace(LATIN, (m) => LATIN_WORDS.get(m.toLowerCase()) ?? m.split("-").map((p) => one(p.replaceAll("'", ""))).join(" "));
}
function symbols(text) {
  text = text.replace(/\+(?=[аеёиоуыэюяАЕЁИОУЫЭЮЯ])/g, "\0");
  for (const [s, words] of Object.entries(T.SYMBOLS)) text = text.replaceAll(s, words);
  return text.replaceAll("\0", "+");
}
// Latin letters that look Russian inside a Russian word.
const LOOKALIKE = new Map([..."ABCEHKMOPTXaceopxy"].map((c, i) => [c, "АВСЕНКМОРТХасеорху"[i]]));
const homoglyphs = (text) => text.replace(/[а-яёА-ЯЁA-Za-z0-9+]+/g, (token) => {
  const foreign = token.match(/[A-Za-z]/g);
  if (!foreign || /\d/.test(token) || !/[а-яёА-ЯЁ]/.test(token) || /^[A-Z]{2,}/.test(token) || !foreign.every((c) => LOOKALIKE.has(c))) return token;
  return [...token].map((c) => LOOKALIKE.get(c) ?? c).join("");
});

const PASSES = [phones, dates, times, groupsOf, years, romans, abbreviations, places, signs, fractions, powers, quantities, standalone, acronyms, latin, symbols];
export function normalize(text) {
  text = homoglyphs(unify(text.replace(/(?<=\d)(?=[½¼¾⅓⅔])/g, " и ")))
    .replace(/(?<=[A-Za-z])(?=\d)|(?<=\d)(?=[A-Za-z])/g, " ")
    .replace(/(?<=[а-яёА-ЯЁA-Za-z])-(?=\d)|(?<=\d)-(?=[A-Za-z])/g, " ")
    .replace(/[ \t]+/g, " ");
  return tidy(PASSES.reduce((t, pass) => pass(t), text));
}
