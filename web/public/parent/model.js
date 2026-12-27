// The toy's storage blobs as the parent app reads and writes them (ADR 0008).
// The formats are the brain's own (toy/brain/src/profile.cpp, feedback.cpp):
// line-based "key=value" text. Keys this file does not know are kept as they
// were, so an older parent app never drops what a newer toy saved.

export const BANDS = ["2", "3-4", "5-6", "7-8", "9-10"];
export const MEMORY_TOPICS = ["family", "friends", "pets", "likes", "dislikes", "activities", "plans", "feelings", "other"];
export const MARK_REASONS = ["too_hard", "too_easy", "scary", "rude", "not_funny", "wrong_for_age", "wrong_fact", "other"];
// Reasons a mark applies to the whole family for (ADR 0003, owner's choice).
export const FAMILY_REASONS = new Set(["scary", "rude", "not_funny", "wrong_fact", "other"]);
// Favourite colours, as colours() in the brain's nlu.cpp.
export const COLOURS = {
  red: "Red", orange: "Orange", yellow: "Yellow", green: "Green", lightblue: "Light blue", blue: "Blue", purple: "Purple",
  pink: "Pink", white: "White", black: "Black", brown: "Brown", grey: "Grey", gold: "Gold", turquoise: "Turquoise",
};
export const MAX_AVOID = 20;
export const MAX_MEMORIES = 300;
// Where a fact is true (ADR 0017): "real" is the child's life as they tell it.
export const WORLDS = ["real", "pretend", "story", "dream", "unsure"];
// The part of the profile that fills up in talk and games, as aboutFields() in
// the brain's profile.cpp. list: several values.
export const ABOUT_FIELDS = [
  ["fav_food", "Favourite food"], ["fav_toy", "Favourite toy"], ["fav_book", "Favourite book or fairy tale"],
  ["fav_character", "Favourite cartoon or hero"], ["fav_song", "Favourite song"], ["fav_game", "Favourite game away from this toy"],
  ["fav_activity", "Loves doing most"], ["fav_place", "Favourite place"], ["dream_job", "Wants to be when they grow up"],
  ["sleeps_with", "Takes to bed"], ["family", "People in the family", true], ["friends", "Friends", true], ["pets", "Pets", true],
  ["learning", "Is learning to", true], ["dislikes", "Does not like", true], ["afraid_of", "Is afraid of", true],
].map(([id, label, list = false]) => ({ id, label, list }));
export const MAX_ABOUT_LIST = 6;
export const MAX_FORGOTTEN = 200;
// Maths practice and homework (ADR 0018, 0021), as toy/brain/src/practice.cpp writes it.
export const MAX_HARD_SUMS = 60;
export const SUM_STAGES = 5;
export const SUM_KINDS = { "+": "Adding", "-": "Taking away", x: "Times tables", ":": "Dividing" };

// Profile keys in the order the brain writes them.
const PROFILE_KEYS = ["version", "lang", "child_name", "toy_name", "age", "age_set", "band", "colour", "animal", "introduced", "birthday"];

// One line, as the brain stores it.
export function clean(v) {
  return String(v ?? "").replace(/[\r\n]+/g, " ").trim();
}
// A field of a feedback note: no line breaks, tabs or field separators.
function cleanField(v) {
  return String(v ?? "").replace(/[\r\n\t|]/g, " ").trim();
}

// "a|b|c|d" in n parts, the last one with whatever bars it holds.
function split(v, n) {
  const parts = v.split("|");
  return parts.length < n ? parts : [...parts.slice(0, n - 1), parts.slice(n - 1).join("|")];
}

export function parseProfile(text) {
  const p = { fields: {}, memories: [], avoid: [], locked: [], about: [], games: [], practice: { on: true, tellAnswers: true, hard: [], months: [] }, forgotten: [], extra: [] };
  for (const raw of String(text ?? "").split("\n")) {
    const line = raw.replace(/\r$/, "");
    const eq = line.indexOf("=");
    if (eq < 0) continue;
    const k = line.slice(0, eq), v = line.slice(eq + 1);
    if (k === "memory" || k === "kept" || k === "was" || k === "imagined") {
      const at = k === "imagined" ? v.indexOf("|") : -1;
      if (k === "imagined" && at < 0) continue;
      const world = k === "imagined" ? v.slice(0, at) : "real";
      const [day, topic, text] = split(v.slice(at + 1), 3);
      if (text === undefined) continue;
      const name = world.replace(/\+$/, "");
      p.memories.push({ day, topic, text, world: WORLDS.includes(name) ? name : "unsure", kept: k === "kept" || world.endsWith("+"), past: k === "was" });
    } else if (k === "about") {
      const [id, day, kept, text] = split(v, 4);
      if (text && ABOUT_FIELDS.some((f) => f.id === id)) p.about.push({ id, text, day, kept: kept === "1" });
      else p.extra.push(line);  // a newer toy's field
    } else if (k === "played") {
      const [id, times, day] = split(v, 3);
      if (day !== undefined) p.games.push({ id, times: parseInt(times, 10) || 0, day });
    } else if (k === "practice") {
      p.practice.on = v !== "0";
    } else if (k === "homework") {
      p.practice.tellAnswers = v !== "hints";
    } else if (k === "sum") {
      const [sum, stage, due, last] = v.split("|");
      if (/^\d{1,3}[-+x:]\d{1,3}$/.test(sum) && +stage >= 0 && +stage < SUM_STAGES && day(due) && day(last) && p.practice.hard.length < MAX_HARD_SUMS)
        p.practice.hard.push({ sum, stage: +stage, due, last });
    } else if (k === "maths") {
      const [month, op, ...n] = v.split("|");
      if (/^\d{4}-\d{2}$/.test(month) && op in SUM_KINDS && n.length === 3 && n.every((x) => /^\d{1,5}$/.test(x)))
        p.practice.months.push({ month, op, alone: +n[0], helped: +n[1], told: +n[2] });
    } else if (k === "locked") {
      p.locked.push(v);
    } else if (k === "forgot") {
      p.forgotten.push(v);
    } else if (k === "avoid") {
      if (v && p.avoid.length < MAX_AVOID) p.avoid.push(v);
    } else if (PROFILE_KEYS.includes(k)) {
      p.fields[k] = v;
    } else {
      p.extra.push(line);
    }
  }
  return p;
}

export function serializeProfile(p) {
  const f = { version: "2", lang: "ru", age: "0", introduced: "0", ...p.fields };
  let out = "";
  for (const k of PROFILE_KEYS) out += `${k}=${clean(f[k] ?? "")}\n`;
  for (const t of p.avoid) if (clean(t)) out += `avoid=${clean(t)}\n`;
  for (const k of p.locked) out += `locked=${clean(k)}\n`;
  for (const a of p.about) out += `about=${clean(a.id)}|${clean(a.day)}|${a.kept ? 1 : 0}|${clean(a.text)}\n`;
  for (const g of p.games) out += `played=${clean(g.id)}|${g.times}|${clean(g.day)}\n`;
  if (!p.practice.on) out += "practice=0\n";
  if (!p.practice.tellAnswers) out += "homework=hints\n";
  for (const h of p.practice.hard) out += `sum=${h.sum}|${h.stage}|${h.due}|${h.last}\n`;
  for (const m of p.practice.months) out += `maths=${m.month}|${m.op}|${m.alone}|${m.helped}|${m.told}\n`;
  for (const m of p.memories) {
    const start = m.world !== "real" ? `imagined=${m.world}${m.kept ? "+" : ""}|` : m.kept ? "kept=" : m.past ? "was=" : "memory=";
    out += `${start}${clean(m.day)}|${clean(m.topic)}|${clean(m.text)}\n`;
  }
  for (const f of p.forgotten.slice(-MAX_FORGOTTEN)) out += `forgot=${clean(f)}\n`;
  for (const line of p.extra) out += line + "\n";
  return out;
}

// What a deleted fact leaves behind, so that the toy does not learn it again
// from the same words: a number, not the words. Must equal factPrint() in
// toy/brain/src/memory.cpp (both tests hold the same table).
export function factPrint(text) {
  const words = String(text ?? "").toLowerCase().replace(/ё/g, "е").replace(/\u2019/g, "'")
    .match(/[a-z\u0400-\u04ff0-9]+(?:[-'](?=[a-z\u0400-\u04ff])[a-z\u0400-\u04ff0-9]+)*/g) ?? [];
  const cut = (all) => [...new Set(all.map((w) => w.slice(0, 5)))].sort();
  const long = cut(words.filter((w) => w.length >= 3));
  let f = 1469598103934665603n;
  for (const c of new TextEncoder().encode((long.length ? long : cut(words)).join(" ")))
    f = BigInt.asUintN(64, (f ^ BigInt(c)) * 1099511628211n);
  return f.toString(16).padStart(16, "0");
}

export function parseFeedback(text) {
  const notes = [], extra = [];
  for (const raw of String(text ?? "").split("\n")) {
    const line = raw.replace(/\r$/, "");
    if (!line.startsWith("note=")) {
      if (line && !line.startsWith("version=")) extra.push(line);
      continue;
    }
    const f = line.slice(5).split("|");
    if (f.length < 10 || !f[7]) continue;
    notes.push({
      day: f[0], child: f[1], reason: f[2], lang: f[3], band: f[4], active: f[5] !== "0",
      source: f[6], line: f[7], note: f[8], better: f.slice(9).join(" "),
    });
  }
  return { notes, extra };
}

export function serializeFeedback(book) {
  let out = "version=1\n";
  for (const n of book.notes) {
    out += "note=" + [n.day, n.child, n.reason, n.lang, n.band, n.active ? "1" : "0", n.source, n.line, n.note, n.better]
      .map(cleanField).join("|") + "\n";
  }
  for (const line of book.extra) out += line + "\n";
  return out;
}

// "2026-12-20" -> [2026, 12, 20], or null.
function day(d) {
  const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(d ?? ""));
  if (!m) return null;
  const y = +m[1], mo = +m[2], dd = +m[3];
  return y > 1900 && mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31 ? [y, mo, dd] : null;
}

// Whole years from one day to another, as toy/brain/src/age.cpp counts them.
export function yearsBetween(from, to) {
  const a = day(from), b = day(to);
  if (!a || !b) return 0;
  let years = b[0] - a[0];
  if (b[1] < a[1] || (b[1] === a[1] && b[2] < a[2])) years--;
  return years > 0 ? years : 0;
}

export function bandForAge(age) {
  if (age <= 0) return "3-4";
  if (age <= 2) return "2";
  if (age <= 4) return "3-4";
  if (age <= 6) return "5-6";
  if (age <= 8) return "7-8";
  return "9-10";
}

// Today's age as the brain will see it: the birthday wins when it gives 1 to 14.
export function currentAge(fields, today) {
  if (day(fields.birthday)) {
    const y = yearsBetween(fields.birthday, today);
    if (y >= 1 && y <= 14) return y;
  }
  const age = parseInt(fields.age, 10) || 0;
  return age > 0 ? age + yearsBetween(fields.age_set, today) : 0;
}

export function bandFor(fields, today) {
  const pinned = fields.band === "9-10+" || fields.band === "9+" ? "9-10" : fields.band;
  return BANDS.includes(pinned) ? pinned : bandForAge(currentAge(fields, today));
}

// A birthday the parent app accepts: a real day, 1 to 14 years ago.
export function validBirthday(b, today) {
  if (b === "") return true;
  const y = yearsBetween(b, today);
  return day(b) !== null && y >= 1 && y <= 14;
}

export function addAvoid(list, topic) {
  const t = clean(topic).slice(0, 80);
  if (!t || list.length >= MAX_AVOID || list.some((x) => x.toLowerCase() === t.toLowerCase())) return list;
  return [...list, t];
}

export function today(now = new Date()) {
  const p = (n) => String(n).padStart(2, "0");
  return `${now.getFullYear()}-${p(now.getMonth() + 1)}-${p(now.getDate())}`;
}
