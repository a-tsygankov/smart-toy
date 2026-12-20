// The toy's storage blobs as the parent app reads and writes them (ADR 0007).
// The formats are the brain's own (toy/brain/src/profile.cpp, feedback.cpp):
// line-based "key=value" text. Keys this file does not know are kept as they
// were, so an older parent app never drops what a newer toy saved.

export const BANDS = ["2", "3-4", "5-6", "7-8", "9-10"];
export const MEMORY_TOPICS = ["family", "friends", "pets", "likes", "dislikes", "activities", "plans", "feelings", "other"];
export const MARK_REASONS = ["too_hard", "too_easy", "scary", "rude", "not_funny", "wrong_for_age", "wrong_fact", "other"];
// Reasons a mark applies to the whole family for (ADR 0003, owner's choice).
export const FAMILY_REASONS = new Set(["scary", "rude", "not_funny", "wrong_fact", "other"]);
export const MAX_AVOID = 20;
export const MAX_MEMORIES = 60;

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

export function parseProfile(text) {
  const p = { fields: {}, memories: [], avoid: [], extra: [] };
  for (const raw of String(text ?? "").split("\n")) {
    const line = raw.replace(/\r$/, "");
    const eq = line.indexOf("=");
    if (eq < 0) continue;
    const k = line.slice(0, eq), v = line.slice(eq + 1);
    if (k === "memory") {
      const a = v.indexOf("|"), b = a < 0 ? -1 : v.indexOf("|", a + 1);
      if (b >= 0) p.memories.push({ day: v.slice(0, a), topic: v.slice(a + 1, b), text: v.slice(b + 1) });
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
  for (const m of p.memories) out += `memory=${clean(m.day)}|${clean(m.topic)}|${clean(m.text)}\n`;
  for (const line of p.extra) out += line + "\n";
  return out;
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
