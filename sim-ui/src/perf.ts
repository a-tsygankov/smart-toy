// The performance log and its report. Pure functions, no page
// (test/perf.test.mjs); web/perf-report.mjs prints the same report from a file.
import type { Hint } from "./hint.js";
import { PERF } from "./hint-words.js";

/** The simulator started. */
export interface PerfRun { t: "run"; at: string; run: string; build?: string; system?: string; cores?: number; /** Until the device was up. */ readyMs?: number; memory?: number }
/** Its load over the last `seconds`. What a simulator cannot measure is left out. */
export interface PerfUse {
  t: "use"; at: string; run: string; seconds: number;
  /** Processor time, 100 = one core fully used. */
  cpu?: number;
  /** The whole computer, 0..100. */
  computer?: number;
  /** A page's main thread, 0..100: the nearest a browser tells to `cpu`. */
  busy?: number;
  /** Megabytes. */
  memory?: number; peak?: number;
  /** Pictures drawn a second, and the longest time the device stood still, ms. */
  pictures?: number; gap?: number;
}
/** One answered turn; times in ms. */
export interface PerfTurn { t: "turn"; at: string; run: string; hearing?: string; audio?: number; hear?: number; llm?: string; think?: number; voice?: string; make?: number; speech?: number; total?: number }
/** One request to a language model. */
export interface PerfCall { t: "call"; at: string; run: string; provider: string; model: string; for?: string; failed?: string; ms: number; out?: number; in?: number; promptTokens?: number; answerTokens?: number }
export type PerfRow = PerfRun | PerfUse | PerfTurn | PerfCall;

/** `slow`: 9 of 10 are faster. */
export interface Spread { n: number; median: number; slow: number; max: number }
export interface ModelUse { id: string; calls: number; ahead: number; failed: number; reasons: [string, number][]; time: Spread | null; promptTokens: number; answerTokens: number; kb: number }
export interface Slice { key: string; turns: number; total: Spread | null; calls: number; failed: number; tokens: number; load: number | null; memory: number | null }
export interface PerfReport {
  origin: string;
  from: string; to: string;
  runs: number; hours: number; systems: string[]; cores: number;
  cpu: { mean: number; slow: number; max: number } | null;
  busy: { mean: number; slow: number; max: number } | null;
  computer: { mean: number; max: number } | null;
  memory: { median: number; max: number; /** MB an hour in the run that grew most; null: no run was long enough. */ growth: number | null } | null;
  pictures: { median: number; low: number } | null;
  gap: Spread | null;
  ready: Spread | null;
  turns: { n: number; hear: Spread | null; think: Spread | null; make: Spread | null; total: Spread | null };
  slowest: PerfTurn[];
  models: ModelUse[];
  days: Slice[]; builds: Slice[];
  /** What stands out, in words. */
  watch: string[];
}

const known = (list: (number | undefined)[]): number[] => list.filter((n): n is number => typeof n === "number" && isFinite(n));
const sum = (list: number[]): number => list.reduce((a, b) => a + b, 0);
/** The value that a share `p` of the list does not exceed. */
export function percentile(list: number[], p: number): number {
  const s = [...list].sort((a, b) => a - b);
  return s[Math.min(s.length - 1, Math.max(0, Math.ceil(p * s.length) - 1))] ?? 0;
}
const spread = (list: (number | undefined)[]): Spread | null => {
  const v = known(list);
  return v.length ? { n: v.length, median: percentile(v, 0.5), slow: percentile(v, 0.9), max: percentile(v, 1) } : null;
};
/** Mean of a load, each sample as heavy as the time it covers. */
function load(use: PerfUse[], of: (u: PerfUse) => number | undefined): { mean: number; slow: number; max: number } | null {
  const u = use.filter((x) => typeof of(x) === "number" && x.seconds > 0);
  if (!u.length) return null;
  const v = u.map((x) => of(x)!);
  return { mean: sum(u.map((x) => of(x)! * x.seconds)) / sum(u.map((x) => x.seconds)), slow: percentile(v, 0.9), max: percentile(v, 1) };
}

/** The rows in a log file, one JSON object a line; broken lines are left out. */
export function parsePerf(text: string): PerfRow[] {
  return text.split("\n").flatMap((line) => {
    try { const r = JSON.parse(line) as unknown; return isPerfRow(r) ? [r] : []; } catch { return []; }
  });
}
export function isPerfRow(r: unknown): r is PerfRow {
  const o = r as Record<string, unknown> | null;
  return !!o && typeof o === "object" && typeof o["at"] === "string" && typeof o["run"] === "string" && ["run", "use", "turn", "call"].includes(o["t"] as string);
}

// How memory grew in the runs of half an hour or more: the last quarter against
// the second (the first is still loading).
function growth(use: PerfUse[]): number | null {
  let most: number | null = null;
  const runs = new Map<string, PerfUse[]>();
  for (const u of use) if (typeof u.memory === "number") runs.set(u.run, [...(runs.get(u.run) ?? []), u]);
  for (const list of runs.values()) {
    const hours = sum(list.map((u) => u.seconds)) / 3600, q = Math.floor(list.length / 4);
    if (hours < 0.5 || q < 2) continue;
    const at = (from: number): number => percentile(list.slice(from, from + q).map((u) => u.memory!), 0.5);
    const g = (at(list.length - q) - at(q)) / (hours / 2);
    if (most === null || g > most) most = g;
  }
  return most;
}

function models(calls: PerfCall[]): ModelUse[] {
  const by = new Map<string, PerfCall[]>();
  for (const c of calls) { const id = `${c.provider}/${c.model}`; by.set(id, [...(by.get(id) ?? []), c]); }
  return [...by].map(([id, list]) => {
    const reasons = new Map<string, number>();
    for (const c of list) if (c.failed) reasons.set(c.failed, (reasons.get(c.failed) ?? 0) + 1);
    return { id, calls: list.length, ahead: list.filter((c) => c.for === "ahead").length, failed: list.filter((c) => c.failed).length,
      reasons: [...reasons].sort((a, b) => b[1] - a[1]), time: spread(list.filter((c) => !c.failed && c.for !== "ahead").map((c) => c.ms)),
      promptTokens: sum(known(list.map((c) => c.promptTokens))), answerTokens: sum(known(list.map((c) => c.answerTokens))),
      kb: sum(known(list.flatMap((c) => [c.out, c.in]))) / 1024 };
  }).sort((a, b) => b.calls - a.calls);
}

function slices(rows: PerfRow[], key: (r: PerfRow) => string): Slice[] {
  const by = new Map<string, PerfRow[]>();
  for (const r of rows) { const k = key(r); const had = by.get(k); if (had) had.push(r); else by.set(k, [r]); }
  return [...by].map(([k, list]) => {
    const use = list.filter((r): r is PerfUse => r.t === "use"), calls = list.filter((r): r is PerfCall => r.t === "call"), turns = list.filter((r): r is PerfTurn => r.t === "turn");
    return { key: k, turns: turns.length, total: spread(turns.map((t) => t.total)), calls: calls.length, failed: calls.filter((c) => c.failed).length,
      tokens: sum(known(calls.flatMap((c) => [c.promptTokens, c.answerTokens]))), load: (load(use, (u) => u.cpu) ?? load(use, (u) => u.busy))?.mean ?? null,
      memory: known(use.map((u) => u.memory)).length ? percentile(known(use.map((u) => u.memory)), 1) : null };
  });
}

const localDay = (iso: string): string => { const d = new Date(iso), two = (n: number) => String(n).padStart(2, "0"); return isNaN(+d) ? iso.slice(0, 10) : `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())}`; };
export const duration = (ms: number): string => (ms < 995 ? `${Math.round(ms)} ms` : `${(ms / 1000).toFixed(1)} s`);
const share = (n: number, of: number): string => `${Math.round((n / Math.max(1, of)) * 100)}%`;

// Limits for what stands out. The answer should begin within about 2 s
// (docs/handoffs/architecture.md); the others are plain good sense.
const ANSWER_MS = 2000, SLOW_ANSWER_MS = 4000, FAILED = 0.1, HALF = 50, STILL_MS = 1000, GROWTH_MB = 30, LOW_PICTURES = 15;

function standsOut(r: PerfReport): string[] {
  const out: string[] = [], total = r.turns.total, enough = r.hours >= 1 / 12; // the load of a short visit is mostly its start
  if (total && total.median > ANSWER_MS) out.push(`Half of the answers take longer than ${duration(total.median)}; the goal is about ${duration(ANSWER_MS)}.`);
  else if (total && total.n >= 10 && total.slow > SLOW_ANSWER_MS) out.push(`One answer in ten takes longer than ${duration(total.slow)}.`);
  for (const m of r.models) if (m.calls >= 10 && m.failed / m.calls > FAILED) out.push(`${m.id} failed ${m.failed} of ${m.calls} times (${m.reasons.map(([why, n]) => `${why} ${n}`).join(", ")}).`);
  if (enough && r.computer && r.computer.mean > HALF) out.push(`The whole computer was ${Math.round(r.computer.mean)}% busy on average.`);
  if (enough && r.busy && r.busy.mean > HALF) out.push(`The page's main thread was busy ${Math.round(r.busy.mean)}% of the time.`);
  if (r.gap && r.gap.max > STILL_MS) out.push(`The toy stood still for up to ${duration(r.gap.max)}.`);
  if (r.memory?.growth && r.memory.growth > GROWTH_MB) out.push(`Memory grew by about ${Math.round(r.memory.growth)} MB an hour in one run.`);
  if (enough && r.pictures && r.pictures.median < LOW_PICTURES) out.push(`Only ${r.pictures.median.toFixed(0)} pictures a second.`);
  return out;
}

/**
 * One report for each kind of simulator in the log ("desktop", "web"): their figures are measured differently.
 * since: ISO time; older rows only tell which version a run was.
 */
export function perfReports(rows: PerfRow[], since = ""): PerfReport[] {
  const started = rows.filter((r): r is PerfRun => r.t === "run"), build = new Map(started.map((r) => [r.run, r.build || "unknown"]));
  const sorted = rows.filter((r) => r.at >= since).sort((a, b) => (a.at < b.at ? -1 : a.at > b.at ? 1 : 0));
  const origins = [...new Set(sorted.map((r) => r.run.split("-")[0]!))].sort();
  return origins.map((origin) => {
    const own = sorted.filter((r) => r.run.startsWith(origin + "-"));
    const pick = <T extends PerfRow["t"]>(t: T) => own.filter((r): r is Extract<PerfRow, { t: T }> => r.t === t);
    const runs = pick("run"), use = pick("use"), turns = pick("turn"), calls = pick("call");
    const seen = new Set(own.map((r) => r.run)), whose = started.filter((r) => seen.has(r.run));
    const memory = known(use.map((u) => u.memory)), pictures = known(use.map((u) => u.pictures)), computer = load(use, (u) => u.computer);
    const report: PerfReport = {
      origin, from: own[0]!.at, to: own[own.length - 1]!.at,
      runs: seen.size, hours: sum(use.map((u) => u.seconds)) / 3600,
      systems: [...new Set(whose.map((r) => r.system).filter((s): s is string => !!s))], cores: Math.max(0, ...known(whose.map((r) => r.cores))),
      cpu: load(use, (u) => u.cpu), busy: load(use, (u) => u.busy), computer: computer && { mean: computer.mean, max: computer.max },
      memory: memory.length ? { median: percentile(memory, 0.5), max: Math.max(percentile(memory, 1), percentile(known(use.map((u) => u.peak)), 1)), growth: growth(use) } : null,
      pictures: pictures.length ? { median: percentile(pictures, 0.5), low: percentile(pictures, 0.1) } : null,
      gap: spread(use.map((u) => u.gap)), ready: spread(runs.map((r) => r.readyMs)),
      // Typed words are "recognised" in no time: they say nothing about hearing.
      turns: { n: turns.length, hear: spread(turns.map((t) => (t.hear ? t.hear : undefined))), think: spread(turns.map((t) => t.think)), make: spread(turns.map((t) => t.make)), total: spread(turns.map((t) => t.total)) },
      slowest: turns.filter((t) => typeof t.total === "number").sort((a, b) => b.total! - a.total!).slice(0, 5),
      models: models(calls),
      days: slices(own, (r) => localDay(r.at)), builds: slices(own, (r) => build.get(r.run) ?? "unknown"),
      watch: [],
    };
    report.watch = standsOut(report);
    return report;
  });
}

// ------------------------------------------------------------------ as tables

/** headHints: what each column means; rowHints: what each row's first cell means. */
export interface PerfTable { title: string; head: string[]; headHints: (Hint | undefined)[]; rows: string[][]; rowHints?: (Hint | undefined)[]; note?: string }
const n0 = (n: number): string => Math.round(n).toLocaleString("en-US");
const mb = (n: number): string => n0(n) + " MB";
const pct = (n: number): string => (n < 10 ? n.toFixed(1) : n0(n)) + "%";

/** The report as tables of words, the same for a page and for text. */
export function perfTables(r: PerfReport): PerfTable[] {
  type Row = [Hint, ...string[]];
  const load: Row[] = [], times = (hint: Hint, name: string, s: Spread | null): Row[] => (s ? [[hint, name, duration(s.median), duration(s.slow), duration(s.max), n0(s.n)]] : []);
  if (r.cpu) load.push([PERF.cpu, "Processor, toy (100% = one core)", pct(r.cpu.mean), pct(r.cpu.slow), pct(r.cpu.max)]);
  if (r.computer) load.push([PERF.computer, `Processor, whole computer${r.cores ? ` (${r.cores} cores)` : ""}`, pct(r.computer.mean), "", pct(r.computer.max)]);
  if (r.busy) load.push([PERF.busy, "Page's main thread busy (estimate)", pct(r.busy.mean), pct(r.busy.slow), pct(r.busy.max)]);
  if (r.memory) load.push([PERF.memory, r.origin === "web" ? "Memory (estimate)" : "Memory, toy", mb(r.memory.median), "", mb(r.memory.max)]);
  if (r.memory?.growth != null) load.push([PERF.growth, "Memory growth an hour", mb(r.memory.growth), "", ""]);
  if (r.gap) load.push([PERF.gap, "Longest standstill in a sample", duration(r.gap.median), duration(r.gap.slow), duration(r.gap.max)]);
  if (r.pictures) load.push([PERF.pictures, "Pictures a second", n0(r.pictures.median), `${n0(r.pictures.low)} at worst`, ""]);
  const answers = [...times(PERF.hear, "Recognising speech", r.turns.hear), ...times(PERF.think, "Language model", r.turns.think), ...times(PERF.make, "Making the voice", r.turns.make), ...times(PERF.total, "Whole answer", r.turns.total), ...times(PERF.ready, "Starting the simulator", r.ready)];
  const words = (rows: Row[]) => ({ rows: rows.map(([, ...cells]) => cells as string[]), rowHints: rows.map(([hint]) => hint) });
  const slices = (title: string, first: string, firstHint: Hint, list: Slice[]): PerfTable => ({ title, head: [first, "Turns", "Answer, usual", "Model queries", "Failed", "Tokens", r.cpu ? "Processor" : "Page busy", "Memory, most"],
    headHints: [firstHint, PERF.turns, PERF.total, PERF.queries, PERF.failed, PERF.tokens, r.cpu ? PERF.cpu : PERF.busy, PERF.memory],
    rows: list.map((d) => [d.key, n0(d.turns), d.total ? duration(d.total.median) : "–", n0(d.calls), d.calls ? share(d.failed, d.calls) : "–", n0(d.tokens), d.load === null ? "–" : pct(d.load), d.memory === null ? "–" : mb(d.memory)]) });
  return [
    { title: "Load", head: ["", "Usual", "1 in 10 above", "Most"], headHints: [undefined, PERF.loadUsual, PERF.loadSlow, PERF.loadMost], ...words(load) },
    { title: "How long an answer takes", head: ["", "Usual", "1 in 10 slower", "Slowest", "Times"], headHints: [undefined, PERF.usual, PERF.slow, PERF.slowest, PERF.times],
      note: "Usual is the middle value. The parts are measured one by one, so they do not add up exactly.", ...words(answers) },
    { title: "Queries to language models", head: ["Model", "Queries", "Failed", "Usual", "1 in 10 slower", "Tokens in", "Tokens out", "Data"],
      headHints: [PERF.model, PERF.queries, PERF.failed, PERF.usual, PERF.slow, PERF.tokensIn, PERF.tokensOut, PERF.data],
      rows: r.models.map((m) => [m.id, n0(m.calls) + (m.ahead ? ` (${n0(m.ahead)} ahead of time)` : ""), m.failed ? `${share(m.failed, m.calls)}: ${m.reasons.map(([why, n]) => `${why} ${n}`).join(", ")}` : "none",
        m.time ? duration(m.time.median) : "–", m.time ? duration(m.time.slow) : "–", n0(m.promptTokens), n0(m.answerTokens), n0(m.kb) + " KB"]) },
    { title: "The slowest answers", head: ["When", "Whole", "Recognising", "Model", "Voice", "Voice used"], headHints: [PERF.when, PERF.total, PERF.hear, PERF.think, PERF.make, PERF.voice],
      rows: r.slowest.map((t) => [new Date(t.at).toLocaleString("en-GB", { day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" }), ...[t.total, t.hear || undefined, t.think, t.make].map((ms) => (ms === undefined ? "–" : duration(ms))), t.voice ?? "–"]) },
    slices("Day by day", "Day", PERF.day, r.days), slices("By version", "Version", PERF.version, r.builds),
  ].filter((t) => t.rows.length);
}

/** One line on what the report covers. */
export function perfCover(r: PerfReport): string {
  const day = (iso: string) => new Date(iso).toLocaleString("en-GB", { day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" });
  const time = r.hours < 1 ? `${Math.max(1, Math.round(r.hours * 60))} min` : `${r.hours.toFixed(1)} h`;
  return `${day(r.from)} to ${day(r.to)}: ${r.runs} ${r.runs === 1 ? "run" : "runs"}, ${time} measured, ${r.turns.n} ${r.turns.n === 1 ? "answer" : "answers"}${r.systems.length ? `, ${r.systems.join(", ")}` : ""}.`;
}

export const ORIGINS: Record<string, string> = { desktop: "Desktop simulator", web: "Hosted simulator" };

/** The report as Markdown, to paste or to keep. */
export function perfText(reports: PerfReport[]): string {
  if (!reports.length) return "Nothing measured in this period.\n";
  const cell = (s: string) => s.replace(/\|/g, "\\|");
  return reports.map((r) => [
    `## ${ORIGINS[r.origin] ?? r.origin}`, perfCover(r),
    r.watch.length ? "**Stands out**\n" + r.watch.map((w) => `- ${w}`).join("\n") : "Nothing stands out.",
    ...perfTables(r).map((t) => `### ${t.title}\n\n| ${t.head.map(cell).join(" | ")} |\n|${t.head.map(() => "---").join("|")}|\n${t.rows.map((row) => `| ${row.map(cell).join(" | ")} |`).join("\n")}${t.note ? `\n\n${t.note}` : ""}`),
  ].join("\n\n")).join("\n\n") + "\n";
}
