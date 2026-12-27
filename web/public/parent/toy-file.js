// The toy as one file, for the parent app: the same file the simulators save
// and load (ADR 0019, docs/protocols/toy-state-v1.md), made from the texts the
// server keeps. The parent app has no toy running, so what the toy's own reader
// checks (toy/bridge/src/toy_state.cpp) is checked here again. Dates are not
// moved here: a file from later than now is for the simulator.
import { MAX_MEMORIES, parseFeedback, parseProfile, serializeFeedback, serializeProfile } from "./model.js";

export const PROFILE = "brain.profile", TALK = "brain.talk", MARKS = "brain.feedback", BEFORE = "brain.before_import";
export const MAX_FILE = 900 * 1024;  // kMaxStateBytes
const FORMAT = "smart-toy-state", VERSION = 1;
const MAX_NOTES = 100, MAX_CHARS = 600, MAX_TALK = 32 * 1024, UNDO_DAYS = 7;
const TALK_KEPT = 12 * 60;  // minutes, IntroductionScenario::kTalkKeptMinutes

const minutes = (at) => Date.parse(at + ":00Z") / 60000;
const isDay = (d) => /^\d{4}-\d{2}-\d{2}$/.test(d) && !Number.isNaN(Date.parse(d)) && new Date(d + "T00:00Z").toISOString().slice(0, 10) === d;
const isTime = (t) => /^\d{4}-\d{2}-\d{2}T([01]\d|2[0-3]):[0-5]\d$/.test(t) && isDay(t.slice(0, 10));
const lines = (text) => text.split("\n").filter(Boolean);
const talkAt = (talk) => /^at=(.*)$/m.exec(talk)?.[1] ?? "";
const goesOn = (talk, now) => { const away = minutes(now) - minutes(talkAt(talk)); return away >= 0 && away <= TALK_KEPT; };

/** "2026-12-24T14:05" by this device's clock. */
export function localTime(now = new Date()) {
  return new Date(now.getTime() - now.getTimezoneOffset() * 60000).toISOString().slice(0, 16);
}

/** texts: { [PROFILE]: "…", [TALK]: "…", [MARKS]: "…" }, as the server keeps them. */
export function writeFile(texts, now, saved, build = "") {
  const talk = texts[TALK] ?? "";
  return JSON.stringify({
    format: FORMAT, version: VERSION, at: now, saved, origin: "web", build,
    profile: lines(texts[PROFILE] ?? ""), talk: goesOn(talk, now) ? lines(talk) : [],
    marks: parseFeedback(texts[MARKS]).notes.length ? lines(texts[MARKS]) : [],
  }, null, 2) + "\n";
}

/** { at, saved, origin, texts }, or an Error with a sentence for a person. */
export function readFile(text) {
  if (new TextEncoder().encode(text).length > MAX_FILE) throw new Error("The file is too big to be a saved toy.");
  let v;
  try { v = JSON.parse(text.replace(/^\uFEFF/, "")); } catch { v = null; }
  if (v?.format !== FORMAT || !(v.version >= 1)) throw new Error("This is not a saved toy.");
  if (v.version > VERSION) throw new Error("This file was saved by a newer version of the toy. Update this page first.");
  if (typeof v.at !== "string" || !isTime(v.at)) throw new Error("The file does not say when it was saved.");
  const joined = (list) => {
    if (list === undefined || list === null) return "";
    if (!Array.isArray(list) || list.some((l) => typeof l !== "string" || /[\r\n\0]/.test(l))) throw new Error("The file is damaged.");
    return list.map((l) => l + "\n").join("");
  };
  const profile = joined(v.profile), marks = joined(v.marks);
  let talk = joined(v.talk);
  const p = parseProfile(profile), notes = parseFeedback(marks).notes, cannot = (why) => new Error(`The file cannot be used: ${why}.`);
  if (p.memories.length > MAX_MEMORIES) throw cannot(`it has more than ${MAX_MEMORIES} facts`);
  if (notes.length > MAX_NOTES) throw cannot("it has too many marks");
  const age = p.fields.age || "0";
  if (!/^\d{1,3}$/.test(age) || +age > 120) throw cannot(`the age is ${age}`);
  for (const x of [...p.memories, ...p.about]) if ([...x.text].length > MAX_CHARS) throw cannot("a fact is too long");
  for (const n of ["child_name", "toy_name", "animal"]) if ([...(p.fields[n] ?? "")].length > MAX_CHARS) throw cannot("a name is too long");
  for (const d of [p.fields.age_set, p.fields.birthday, ...[...p.memories, ...p.about, ...p.games].map((x) => x.day)])
    if (d && !isDay(d)) throw cannot("it has an unreadable date: " + d);
  if (talk.length > MAX_TALK || !isTime(talkAt(talk))) talk = "";
  if (!profile && !notes.length) throw new Error("There is nothing in this file.");
  return {
    at: v.at, saved: String(v.saved ?? "").slice(0, 40), origin: String(v.origin ?? "").slice(0, 40),
    texts: { [PROFILE]: profile && serializeProfile(p), [TALK]: talk, [MARKS]: notes.length ? serializeFeedback(parseFeedback(marks)) : "" },
  };
}

/** What a person sees before anything changes (describeState). */
export function describe(state, now) {
  const p = parseProfile(state.texts[PROFILE]), ago = minutes(now) - minutes(state.at);
  return {
    child: p.fields.child_name ?? "", toy: p.fields.toy_name ?? "", age: +(p.fields.age ?? 0), lang: p.fields.lang ?? "ru",
    facts: p.memories.length, about: p.about.length, games: p.games.reduce((n, g) => n + g.times, 0),
    marks: parseFeedback(state.texts[MARKS]).notes.length, talk: goesOn(state.texts[TALK], now),
    at: state.at, saved: state.saved, origin: state.origin, minutesAgo: ago < 0 ? -1 : ago,
  };
}

/**
 * Answers what the panel of toy-state.js asks.
 * o: { read() -> { texts, versions }: the newest from the server,
 *      put(key, text, version?), remove(key), dirty(): unsaved edits on the page, build }
 */
export function fileDesk(o, clock = () => new Date()) {
  const undoable = (texts) => {
    if (!texts[BEFORE]) return null;
    try {
      const s = readFile(texts[BEFORE]);
      return clock() - Date.parse(s.saved) <= UNDO_DAYS * 86400000 ? s : null;
    } catch { return null; }
  };
  // Keeps the present toy for undo, unless it has only just met somebody and the kept copy knows more (StateDesk::keepCopy).
  const keepCopy = async (texts) => {
    const p = parseProfile(texts[PROFILE] ?? "");
    const knows = p.fields.introduced === "1" || p.memories.length || p.about.length || p.games.length;
    if (!knows && texts[BEFORE]) return;
    if (texts[PROFILE] || parseFeedback(texts[MARKS]).notes.length) await o.put(BEFORE, writeFile(texts, localTime(clock()), clock().toISOString(), o.build?.()));
    else await o.remove(BEFORE);
  };
  const replace = async (state, versions) => {
    // The profile first: when the toy saved meanwhile, nothing has changed yet.
    for (const key of [PROFILE, MARKS, TALK]) {
      if (state.texts[key]) await o.put(key, state.texts[key], versions[key] ?? "");
      else await o.remove(key);
    }
  };
  const jobs = {
    async save() {
      const { texts } = await o.read();
      return { text: writeFile(texts, localTime(clock()), clock().toISOString(), o.build?.()) };
    },
    async look({ text }) { return { about: describe(readFile(text), localTime(clock())) }; },
    async load({ text }) {
      const state = readFile(text), now = localTime(clock());
      if (minutes(state.at) > minutes(now)) throw new Error("This file is from later than now. Load it in the simulator, which can move its dates.");
      const { texts, versions } = await o.read();
      await keepCopy(texts);
      await replace(state, versions);
      return {};
    },
    async undo() {
      const { texts, versions } = await o.read(), state = undoable(texts);
      if (!state) throw new Error("There is nothing to go back to.");
      const present = texts[PROFILE] || parseFeedback(texts[MARKS]).notes.length ? writeFile(texts, localTime(clock()), clock().toISOString(), o.build?.()) : "";
      await replace(state, versions);
      // The way back has a way back.
      if (present) await o.put(BEFORE, present);
      else await o.remove(BEFORE);
      return {};
    },
    async undoable() {
      const state = undoable((await o.read()).texts);
      return { about: state && describe(state, localTime(clock())) };
    },
  };
  return async (request) => {
    try {
      if (["load", "undo", "save"].includes(request.do) && o.dirty()) throw new Error("Save or discard your changes first.");
      return { ok: true, text: "", about: null, ...await jobs[request.do](request) };
    } catch (e) { return { ok: false, text: e.message, about: null }; }
  };
}
