// Recorded runs of written conversations, and how they are compared. Pure
// functions, no page (test/runs.test.mjs). The records come from the simulator.

export interface ScenarioTurn { child?: string; silence?: boolean; note?: string; expect?: Record<string, unknown> }
export interface Scenario {
  id: string;
  title: string;
  lang: string;
  about?: string;
  group?: string;
  now?: string;
  profile?: Record<string, unknown>;
  turns: ScenarioTurn[];
}

export interface RunModel { id: string; provider: string; model: string; /** The provider's best for this device. */ first?: boolean }

export interface RunPlan {
  scenarios: Scenario[];
  models: { provider: string; model: string }[];
  repeat: number;
  everyTurn: boolean;
  patient: boolean;
}

/** What a list of runs shows: the record without its conversation. */
export interface RunHead {
  id: string;
  at: string;
  batch: string;
  origin: string;
  build: string;
  scenario: { id: string; title: string; lang: string; version: string };
  llm: { id: string; provider: string; model: string; used: string };
  everyTurn: boolean;
  patient: boolean;
  attempt: number;
  stopped: string;
  turns: number;
  checks: number; passed: number;
  asked: number; answered: number; dropped: number;
  medianMs: number; slowestMs: number;
  promptTokens: number; completionTokens: number;
  ms: number;
}

export interface RunCheck { what: string; ok: boolean; got?: string }
export interface RunTurn {
  n: number;
  child: string;
  silence: boolean;
  note: string;
  toy: string;
  source: string;
  llm: string;
  llmMs: number;
  waitedMs: number;
  problem: string;
  understood: Record<string, unknown> | null;
  checks: RunCheck[];
  calls: Record<string, unknown>[];
}
export interface RunRecord { format: number; head: RunHead; scenario: Scenario; opening: string; turns: RunTurn[]; prompts: Record<string, string>; profile: Record<string, unknown> }

/** Runs that were started together. */
export interface Batch { id: string; at: string; origin: string; runs: RunHead[]; scenarios: number; models: string[]; passed: number; checks: number }

/** One side of the comparison: a model with its settings in one batch. */
export interface Column { key: string; llm: RunHead["llm"]; everyTurn: boolean; patient: boolean; batch: string; origin: string; runs: RunHead[] }

const sum = (runs: RunHead[], f: (r: RunHead) => number): number => runs.reduce((n, r) => n + f(r), 0);

export function batches(heads: RunHead[]): Batch[] {
  const by = new Map<string, RunHead[]>();
  for (const r of heads) { const had = by.get(r.batch); if (had) had.push(r); else by.set(r.batch, [r]); }
  return [...by].map(([id, runs]) => ({
    id, at: id, origin: runs[0]!.origin, runs, scenarios: new Set(runs.map((r) => r.scenario.id)).size,
    models: [...new Set(runs.map((r) => r.llm.id))], passed: sum(runs, (r) => r.passed), checks: sum(runs, (r) => r.checks),
  })).sort((a, b) => (a.id < b.id ? 1 : -1));
}

export function columns(heads: RunHead[]): Column[] {
  const by = new Map<string, Column>();
  for (const r of [...heads].sort((a, b) => (a.id.length - b.id.length) || (a.id < b.id ? -1 : 1))) {
    const key = [r.batch, r.llm.id, r.everyTurn, r.patient].join("|");
    const had = by.get(key);
    if (had) had.runs.push(r);
    else by.set(key, { key, llm: r.llm, everyTurn: r.everyTurn, patient: r.patient, batch: r.batch, origin: r.origin, runs: [r] });
  }
  return [...by.values()];
}

/** One line of the overview: a number per column, null where there is none. */
export interface Measure { label: string; hint: string; values: (number | null)[]; text: string[]; best: number[] }

const share = (part: number, whole: number): number | null => (whole ? part / whole : null);
export const seconds = (ms: number): string => (ms < 0 ? "–" : (ms / 1000).toFixed(ms < 9950 ? 1 : 0) + " s");
const middle = (list: number[]): number | null => (list.length ? [...list].sort((a, b) => a - b)[(list.length - 1) >> 1]! : null);

// The columns with the best value, unless they are all the same.
function best(values: (number | null)[], high: boolean): number[] {
  const known = values.filter((v): v is number => v !== null);
  if (known.length < 2) return [];
  const top = high ? Math.max(...known) : Math.min(...known);
  const which = values.flatMap((v, i) => (v === top ? [i] : []));
  return which.length === known.length ? [] : which;
}

export function overview(cols: Column[]): Measure[] {
  const row = (label: string, hint: string, high: boolean | null, value: (c: Column) => number | null, text: (c: Column, v: number) => string): Measure => {
    const values = cols.map(value);
    return { label, hint, values, text: cols.map((c, i) => (values[i] === null ? "–" : text(c, values[i]!))), best: high === null ? [] : best(values, high) };
  };
  const of = (a: number, b: number): string => `${Math.round((100 * a) / b)}% (${a} of ${b})`;
  return [
    row("Expectations met", "How often the toy did what the scenario expects.", true, (c) => share(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks)), (c) => of(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks))),
    row("Model answered", "Answers that came in time and could be used.", true, (c) => share(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked)), (c) => of(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked))),
    row("Usual answer time", "The middle one of the runs' typical times.", false, (c) => middle(c.runs.filter((r) => r.medianMs >= 0).map((r) => r.medianMs)), (_, v) => seconds(v)),
    row("Slowest answer", "The longest a child would have waited for the model.", false, (c) => { const v = Math.max(-1, ...c.runs.map((r) => r.slowestMs)); return v < 0 ? null : v; }, (_, v) => seconds(v)),
    row("Replies thrown away", "The model's words that did not pass the toy's own safety, language or age check.", false, (c) => (sum(c.runs, (r) => r.answered) ? sum(c.runs, (r) => r.dropped) : null), (_, v) => String(v)),
    row("Tokens a question", "Read and written, as the provider counts them.", null, (c) => share(sum(c.runs, (r) => r.promptTokens + r.completionTokens), sum(c.runs, (r) => r.asked)) || null, (_, v) => Math.round(v).toLocaleString("en")),
    row("Runs cut short", "Stopped by hand, or the model's quota ran out.", null, (c) => c.runs.filter((r) => r.stopped).length, (_, v) => String(v)),
  ];
}

/** The scenarios of these columns, with each column's runs of it in order. */
export function byScenario(cols: Column[]): { id: string; title: string; versions: number; cells: RunHead[][] }[] {
  const ids = new Map<string, string>();
  for (const c of cols) for (const r of c.runs) if (!ids.has(r.scenario.id)) ids.set(r.scenario.id, r.scenario.title);
  return [...ids].map(([id, title]) => {
    const cells = cols.map((c) => c.runs.filter((r) => r.scenario.id === id).sort((a, b) => a.attempt - b.attempt));
    return { id, title, cells, versions: new Set(cells.flat().map((r) => r.scenario.version)).size };
  });
}

const plain = (s: string): string => s.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, " ").trim();

/** The same line of the child beside each other. `differs`: the replies or the checks are not all alike. */
export function sideBySide(records: (RunRecord | null)[]): { child: string; silence: boolean; note: string; turns: (RunTurn | null)[]; differs: boolean }[] {
  const count = Math.max(0, ...records.map((r) => r?.turns.length ?? 0)), rows = [];
  for (let i = 0; i < count; i++) {
    const turns = records.map((r) => r?.turns[i] ?? null), first = turns.find((t): t is RunTurn => !!t)!;
    const written = records.find((r) => r?.scenario.turns[i])?.scenario.turns[i];
    const kinds = new Set(turns.map((t) => t && JSON.stringify([plain(t.toy), t.checks.map((c) => c.ok)])));
    rows.push({ child: written?.child ?? first.child, silence: first.silence, note: first.note, turns, differs: kinds.size > 1 });
  }
  return rows;
}

/** A scenario from the child's lines, one a line; "(silence)" is one. Null when nothing is said. */
export function ownScenario(id: string, title: string, lang: string, text: string, profile?: Record<string, unknown>): Scenario | null {
  const turns = text.split("\n").map((l) => l.trim()).filter(Boolean).map((l): ScenarioTurn => (/^\((silence|тишина)\)$/i.test(l) ? { silence: true } : { child: l }));
  if (!turns.some((t) => t.child)) return null;
  return { id, title: title.trim() || turns.find((t) => t.child)!.child!.slice(0, 40), lang, group: "own", turns, ...(profile ? { profile } : {}) };
}

export const isRecord = (v: unknown): v is RunRecord => {
  const r = v as RunRecord;
  return !!r && r.format === 1 && Array.isArray(r.turns) && typeof r.head?.id === "string" && /^[\w-]{1,80}$/.test(r.head.id) && typeof r.head.batch === "string" && !!r.head.llm && !!r.head.scenario && Array.isArray(r.scenario?.turns);
};
