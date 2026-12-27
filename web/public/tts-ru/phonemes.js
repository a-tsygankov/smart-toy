// Russian text to the ids the tiny-voca-ru model reads.
// Ported from tiny-voca-ru 0.2.3 (Apache-2.0, see NOTICE).
import { TABLES } from "./tables.js";
import { phrasePhones } from "./g2p.js";
import { normalize } from "./normalize.js";
import { rx } from "./regex.js";

const SYMBOLS = TABLES.symbols.SYMBOLS, IDS = new Map(SYMBOLS.map((s, i) => [s, i])), PHONES = new Set(TABLES.symbols.PHONES);
const TOKEN = /[,.?!;:"'()—…]|[^\s,.?!;:"'()—…]+/gu;
const PUNCTUATION = new Set(`,.?!;:"'()—…`);
const PAUSE = new Set(",;:—"), TERMINAL = new Set(".!?");
const stops = (s) => PAUSE.has(s) || TERMINAL.has(s);

const SPACE = /[\s\ufeff]+/gu;
const SENTENCE_END = /(?:(?<=[.!?…])|(?<=[.!?…]["')\]»“]))\s+(?=["'(\[«„]?\+?[A-ZА-ЯЁ0-9])/u;
const ABBREVIATION = rx(String.raw`\b(?:тыс|млн|млрд|руб|коп|долл|ул|пр|просп|пер|наб|пл|обл|кв|корп|стр|рис|табл|см|ср|напр|проф|акад|доц|им|св|гр|тел|др|т\.\s?е|т\.\s?д|т\.\s?п|т\.\s?к|т\.\s?н|г|д|п|т|ч|р|в|с|н)\.$`, "iu");
const INITIAL = rx(String.raw`\b[A-ZА-ЯЁ]\.$`, "u");
const SPOKEN = /[\p{L}\p{N}]/u;

export function splitSentences(text) {
  const parts = [];
  let current = "";
  for (const piece of text.replace(SPACE, " ").trim().split(SENTENCE_END)) {
    current = current ? current + " " + piece : piece;
    const plain = current.replaceAll("+", "");
    if (!ABBREVIATION.test(plain) && !INITIAL.test(plain)) { parts.push(current); current = ""; }
  }
  if (current) parts.push(current);
  return parts.filter((p) => SPOKEN.test(p));
}
function endWithStop(text) {
  const body = text.trimEnd();
  if (!body) return text;
  const last = body.split(SPACE).at(-1);
  const marked = SPOKEN.test(last) ? /[.!?…,;:]["'”’)\]»]*$/u.test(last) : /[.!?…]/u.test(last) || [",", ";", ":"].includes(last);
  return marked ? text : body + ".";
}
/** Too long for the model: at its commas, or in halves. */
export function splitClause(text) {
  const clauses = text.split(/(?<=[,;:—])\s+/u);
  if (clauses.length > 1) return clauses;
  const words = text.split(" "), half = Math.ceil(words.length / 2);
  return words.length < 2 ? [] : [words.slice(0, half).join(" "), words.slice(half).join(" ")];
}
/** The sentences of a line, written out in words. */
export const spokenSentences = (text) => splitSentences(endWithStop(text)).flatMap((s) => splitSentences(normalize(s)));

function pieces(stressed) {
  const out = [];
  let words = [];
  const flush = () => {
    const phrase = words.length ? phrasePhones(words) : [];
    if (phrase.length) out.push({ words: phrase });
    words = [];
  };
  for (const [token] of stressed.matchAll(TOKEN)) if (PUNCTUATION.has(token)) { flush(); out.push({ mark: token }); } else words.push(token);
  flush();
  return out;
}

/** Text with "+" stress marks -> { ids, stress }; null when there is nothing to say. */
export function phonemes(stressed) {
  const list = pieces(stressed), lastSpeech = list.findLastIndex((p) => p.words);
  if (lastSpeech < 0) return null;
  const symbols = ["<bos>"], stress = [0];
  let seen = false;
  const lastSign = () => symbols.findLast((s) => s !== '"') ?? "<bos>";
  const push = (s, level = 0) => { symbols.push(s); stress.push(level); };
  const popPauses = (these) => { while (symbols.length > 1 && these.has(symbols.at(-1))) { symbols.pop(); stress.pop(); } };
  list.forEach(({ mark, words }, index) => {
    if (words) {
      for (const word of words) {
        if (PHONES.has(symbols.at(-1))) push("<sp>");
        for (const [phone, level] of word) push(phone, level);
        seen = true;
      }
      return;
    }
    const more = index < lastSpeech;
    let token = mark;
    if (mark === "'") return;
    if ("()—".includes(mark)) {
      if (!(seen && more) || stops(lastSign())) return;
      token = ",";
    } else if (mark === "…") {
      if (more) { if (!seen || stops(lastSign())) return; token = ","; }
      else { if (list.slice(index + 1).some((p) => p.mark === "!" || p.mark === "?")) return; token = "."; }
    } else if (TERMINAL.has(mark) && more) {
      if (!seen || stops(lastSign())) return;
      token = ",";
    }
    if (PAUSE.has(token)) {
      if (!seen) return;
      if ((token === ";" || token === ":") && symbols.at(-1) === ",") popPauses(new Set(","));
      if (stops(lastSign())) return;
    } else if (TERMINAL.has(token)) {
      popPauses(PAUSE);
      if (TERMINAL.has(lastSign())) return;
    }
    if (symbols.at(-1) !== token) push(token);
  });
  push("<eos>");
  return { ids: symbols.map((s) => IDS.get(s)), stress };
}
export const symbolsOf = (ids) => ids.map((i) => SYMBOLS[i]);
