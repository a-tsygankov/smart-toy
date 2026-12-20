// Parent-app edits as operations over the toy's blobs (ADR 0007). Applying
// them to whatever the server holds now lets a save survive the toy saving
// meanwhile: the toy's new memories stay, the grown-up's edits win.
import { addAvoid, clean, today } from "./model.js";

export const memoryKey = (m) => `${m.day}|${m.topic}|${m.text}`;
export const markKey = (n) => `${n.day}|${n.child}|${n.line}`;

const PROFILE_OPS = new Set(["field", "avoidAdd", "avoidRemove", "forget"]);
const FIELDS = new Set(["child_name", "toy_name", "birthday", "age", "band", "lang"]);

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
  if (op.t === "avoidRemove" && ops.some((o) => o.t === "avoidAdd" && o.v === op.v))
    return ops.filter((o) => !(o.t === "avoidAdd" && o.v === op.v));
  if (op.t === "markActive") return [...ops.filter((o) => !(o.t === "markActive" && o.key === op.key)), op];
  if (op.t === "markDelete") return [...ops.filter((o) => o.key !== op.key || o.t === "forget"), op];
  return [...ops, op];
}

export function applyOps(ops, { profile, feedback }) {
  const p = { ...profile, fields: { ...profile.fields }, avoid: [...profile.avoid], memories: [...profile.memories] };
  const f = { ...feedback, notes: feedback.notes.map((n) => ({ ...n })) };
  for (const op of ops) {
    switch (op.t) {
      case "field": {
        const v = clean(op.v);
        p.fields[op.k] = v;
        // A new age said by a grown-up counts from today, like the toy's.
        if (op.k === "age") p.fields.age_set = v === "0" ? "" : today();
        break;
      }
      case "avoidAdd": p.avoid = addAvoid(p.avoid, op.v); break;
      case "avoidRemove": p.avoid = p.avoid.filter((t) => t !== op.v); break;
      case "forget": p.memories = p.memories.filter((m) => memoryKey(m) !== op.key); break;
      case "markActive": for (const n of f.notes) if (markKey(n) === op.key) n.active = op.v; break;
      case "markDelete": f.notes = f.notes.filter((n) => markKey(n) !== op.key); break;
    }
  }
  return { profile: p, feedback: f };
}
