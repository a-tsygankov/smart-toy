// Parent-app edits as operations over the toy's blobs (ADR 0008). Applying
// them to whatever the server holds now lets a save survive the toy saving
// meanwhile: the toy's new memories stay, the grown-up's edits win.
import { ABOUT_FIELDS, addAvoid, clean, factPrint, MAX_ABOUT_LIST, MAX_FORGOTTEN, today, WORLDS } from "./model.js";

export const memoryKey = (m) => `${m.day}|${m.topic}|${m.text}`;
export const markKey = (n) => `${n.day}|${n.child}|${n.line}`;

const PROFILE_OPS = new Set(["field", "avoidAdd", "avoidRemove", "forget", "about", "keep", "world", "practiceOn", "tellAnswers", "sumForget", "practiceClear"]);
// What the child's talk does not change once a grown-up set it.
const LOCKS = new Set(["child_name", "age", "toy_name", "colour", "animal"]);
const FIELDS = new Set(["child_name", "toy_name", "birthday", "age", "band", "lang", "colour", "animal"]);

// The facts these edits forget, in their own words: the server clears them from
// marks and comments too. A key holds the text, so a second try still knows it.
/** What saving these edits removes for good, in words: ["2 facts", "1 mark"]. */
export function removals(ops) {
  const n = (one, test) => { const k = ops.filter(test).length; return k ? `${k} ${one}${k === 1 ? "" : "s"}` : ""; };
  return [
    n("fact", (op) => op.t === "forget"), n("answer", (op) => op.t === "about" && !op.v.trim()), n("mark", (op) => op.t === "markDelete"),
    n("topic", (op) => op.t === "avoidRemove").replace(/topics?$/, (w) => w + " to avoid"), n("sum", (op) => op.t === "sumForget"),
    ops.some((op) => op.t === "practiceClear") ? "all maths results" : "",
  ].filter(Boolean);
}

export const forgottenTexts = (ops) => ops.filter((op) => op.t === "forget").map((op) => op.key.split("|").slice(2).join("|"));

// Which blob an operation changes.
export function opsTouch(ops, key) {
  return ops.some((op) => (key === "brain.profile") === PROFILE_OPS.has(op.t));
}

// Adds an edit, replacing an earlier one it overrides (the same field, the
// same mark switch) or cancelling its opposite (add then remove a topic).
export function setOp(ops, op) {
  if (op.t === "field") {
    if (!FIELDS.has(op.k)) return ops;
    return [...ops.filter((o) => !(o.t === "field" && o.k === op.k)), op];
  }
  if (op.t === "about") return [...ops.filter((o) => !(o.t === "about" && o.k === op.k)), op];
  if (op.t === "keep" || op.t === "world") return [...ops.filter((o) => !(o.t === op.t && o.key === op.key)), op];
  if (op.t === "practiceOn" || op.t === "tellAnswers") return [...ops.filter((o) => o.t !== op.t), op];
  if (op.t === "avoidRemove" && ops.some((o) => o.t === "avoidAdd" && o.v === op.v))
    return ops.filter((o) => !(o.t === "avoidAdd" && o.v === op.v));
  if (op.t === "markActive") return [...ops.filter((o) => !(o.t === "markActive" && o.key === op.key)), op];
  if (op.t === "markDelete") return [...ops.filter((o) => o.key !== op.key || o.t === "forget"), op];
  return [...ops, op];
}

const without = (list, v) => list.filter((x) => x !== v);

// The values a grown-up typed for one field: what was there and stays keeps its
// day; a new one is theirs; one taken out is not learned again.
function setAbout(p, id, typed) {
  const field = ABOUT_FIELDS.find((f) => f.id === id);
  if (!field) return;
  const texts = [...new Set((field.list ? String(typed).split(",") : [typed]).map((v) => clean(v).slice(0, 60)).filter(Boolean))]
    .slice(0, MAX_ABOUT_LIST);
  const old = p.about.filter((a) => a.id === id);
  p.about = [
    ...p.about.filter((a) => a.id !== id),
    ...texts.map((text) => old.find((a) => a.text === text) ?? { id, text, day: today(), kept: true }),
  ];
  for (const a of old) if (!texts.includes(a.text)) p.forgotten = [...without(p.forgotten, factPrint(a.text)), factPrint(a.text)];
  for (const t of texts) p.forgotten = without(p.forgotten, factPrint(t));
}

export function applyOps(ops, { profile, feedback }) {
  const p = { ...profile, fields: { ...profile.fields }, avoid: [...profile.avoid], memories: profile.memories.map((m) => ({ ...m })), practice: { ...profile.practice } };
  const f = { ...feedback, notes: feedback.notes.map((n) => ({ ...n })) };
  for (const op of ops) {
    switch (op.t) {
      case "field": {
        const v = clean(op.v);
        p.fields[op.k] = v;
        // A new age said by a grown-up counts from today, like the toy's.
        if (op.k === "age") p.fields.age_set = v === "0" ? "" : today();
        if (LOCKS.has(op.k)) p.locked = [...without(p.locked, op.k), ...(v && v !== "0" ? [op.k] : [])];
        break;
      }
      case "avoidAdd": p.avoid = addAvoid(p.avoid, op.v); break;
      case "avoidRemove": p.avoid = p.avoid.filter((t) => t !== op.v); break;
      case "about": setAbout(p, op.k, op.v); break;
      case "forget":
        for (const m of p.memories.filter((m) => memoryKey(m) === op.key && m.topic !== "concern"))
          p.forgotten = [...without(p.forgotten, factPrint(m.text)), factPrint(m.text)].slice(-MAX_FORGOTTEN);
        p.memories = p.memories.filter((m) => memoryKey(m) !== op.key);
        break;
      case "keep":
        for (const m of p.memories) if (memoryKey(m) === op.key) Object.assign(m, { kept: op.v, past: false });
        break;
      case "world":  // a grown-up's word: the toy does not change it back
        if (WORLDS.includes(op.v)) for (const m of p.memories) if (memoryKey(m) === op.key) Object.assign(m, { world: op.v, kept: true, past: false });
        break;
      case "practiceOn": p.practice.on = op.v; break;
      case "tellAnswers": p.practice.tellAnswers = op.v; break;
      case "sumForget": p.practice.hard = p.practice.hard.filter((h) => h.sum !== op.key); break;
      case "practiceClear": Object.assign(p.practice, { hard: [], months: [] }); break;
      case "markActive": for (const n of f.notes) if (markKey(n) === op.key) n.active = op.v; break;
      case "markDelete": f.notes = f.notes.filter((n) => markKey(n) !== op.key); break;
    }
  }
  return { profile: p, feedback: f };
}
