// The tests: programs that check the code, and written conversations played to
// language models (docs/adr/0014).
import { existsSync, readdirSync, statSync } from "node:fs";
import { dirname, join } from "node:path";
import { cell, count, DATA, me, must, npm, parse, readJson, ROOT, run, say, Trouble } from "./base.ts";
import { baseOf, chosen, type Entry, local, online } from "./models.ts";
import { running, stop } from "./processes.ts";
import { start as startModel } from "./servers.ts";
import { build, cmake, mustHave, program } from "./sim.ts";
import { modules } from "./web.ts";

// ------------------------------------------------------------------- the code
const CODE = {
  toy: "the toy, its brain and the desktop simulator (C++)",
  web: "the hosted simulator and the parent app",
  ui: "the interface shared by both simulators",
  cli: "this command",
} as const;
type Code = keyof typeof CODE;
const isCode = (s: string): s is Code => s in CODE;

async function code(which: Code): Promise<void> {
  if (which === "toy") {
    if (!program().startsWith(join(ROOT, "build", "toy"))) await build();
    const c = cmake();
    // ctest is beside cmake.
    const ctest = join(dirname(c), c.endsWith(".exe") ? "ctest.exe" : "ctest");
    return must("The toy's tests", existsSync(ctest) ? ctest : "ctest", ["--test-dir", join(ROOT, "build", "toy"), "-C", "Release", "--output-on-failure", "--parallel", "4"]);
  }
  if (which === "web") {
    await modules();
    await npm(["test"], join(ROOT, "web"));
    return must("The type check", process.execPath, [join("node_modules", "typescript", "bin", "tsc"), "--noEmit"], { cwd: join(ROOT, "web") });
  }
  const dir = join(ROOT, which === "ui" ? "sim-ui" : "cli");
  const has = existsSync(join(dir, "node_modules"));
  if (which === "ui") {
    if (!has) await npm(["ci", "--no-audit", "--no-fund"], dir);
    await npm(["run", "build"], dir);
  }
  await npm(["test"], dir);
}

// ------------------------------------------------------------------- conversations
interface Scenario { id: string; group: string; title: string; turns: unknown[] }
interface Group { id: string; title: string }
interface Set_ { id: string; title: string; scenarios: string[] }

export function conversations(): { scenarios: Scenario[]; sets: Set_[] } {
  const all = readJson<{ groups: Group[]; scenarios: Scenario[] }>(join(ROOT, "web", "public", "scenarios.json"), { groups: [], scenarios: [] });
  const own = readJson<{ sets: Set_[] }>(join(ROOT, "cli", "test-sets.json"), { sets: [] }).sets;
  const ids = (list: Scenario[]): string[] => list.map((s) => s.id);
  return {
    scenarios: all.scenarios,
    sets: [
      { id: "all", title: "Every conversation", scenarios: ids(all.scenarios) },
      ...own,
      ...all.groups.map((g) => ({ ...g, scenarios: ids(all.scenarios.filter((s) => s.group === g.id)) })),
    ],
  };
}

/** Sets and single conversations, mixed, without repeats and in the usual order. */
export function pick(words: string[]): string[] {
  const { scenarios, sets } = conversations();
  const wanted = new Set<string>();
  for (const w of words.flatMap((x) => x.split(",")).filter(Boolean)) {
    const set = sets.find((s) => s.id === w);
    if (set) for (const id of set.scenarios) wanted.add(id);
    else if (scenarios.some((s) => s.id === w)) wanted.add(w);
    else throw new Trouble(`There is no set or conversation "${w}". ${me("test list")} shows them.`);
  }
  return scenarios.map((s) => s.id).filter((id) => wanted.has(id));
}

interface Batch {
  /** What --scenario-llm gets. */
  llm: string[];
  options: string[];
  /** A model on this computer that has to run meanwhile. */
  entry: Entry | null;
}

/** Online models, the script and the usual order go in one run; each local model or server in its own. */
export function batches(ids: string[]): Batch[] {
  const together: Batch = { llm: [], options: [], entry: null };
  const alone: Batch[] = [];
  for (const id of new Set(ids)) {
    if (id === "script" || id === "toy" || online(id)) {
      together.llm.push(id);
      continue;
    }
    const m = local(id);
    if (m.engine === "ollama") alone.push({ llm: [`ollama/${m.alias}`], options: [], entry: m });
    else alone.push({ llm: [m.alias ? `llamacpp/${m.alias}` : "llamacpp"], options: ["--llm-local", baseOf(m)], entry: m });
  }
  return together.llm.length ? [together, ...alone] : alone;
}

interface Head {
  id: string;
  at: string;
  build?: string;
  scenario?: { id?: string };
  llm?: { id?: string } | string;
  passed?: number;
  checks?: number;
  asked?: number;
  answered?: number;
  medianMs?: number;
  stopped?: string;
}
const HEADS = join(DATA, "runs", "heads");
const headFiles = (): string[] => (existsSync(HEADS) ? readdirSync(HEADS).filter((f) => f.endsWith(".json")) : []);

export interface Row { model: string; runs: number; passed: number; checks: number; asked: number; answered: number; ms: number }
export function table(heads: Head[]): Row[] {
  const by = new Map<string, Head[]>();
  for (const h of heads) {
    const model = (typeof h.llm === "string" ? h.llm : h.llm?.id) || "?";
    by.set(model, [...(by.get(model) ?? []), h]);
  }
  const sum = (list: Head[], key: "passed" | "checks" | "asked" | "answered"): number => list.reduce((n, h) => n + (h[key] ?? 0), 0);
  return [...by].map(([model, list]) => {
    const ms = list.filter((h) => (h.answered ?? 0) > 0).map((h) => h.medianMs ?? 0).sort((a, b) => a - b);
    return { model, runs: list.length, passed: sum(list, "passed"), checks: sum(list, "checks"), asked: sum(list, "asked"), answered: sum(list, "answered"), ms: ms[Math.floor(ms.length / 2)] ?? 0 };
  }).sort((a, b) => b.passed / (b.checks || 1) - a.passed / (a.checks || 1));
}

function show(heads: Head[]): void {
  const rows = table(heads);
  if (!rows.length) return say("Nothing was recorded.");
  const w = Math.max(5, ...rows.map((r) => r.model.length)) + 2;
  say(`${cell("Model", w)}${cell("Talks", 7)}${cell("Checks met", 18)}${cell("Usable answers", 16)}Typical answer`);
  for (const r of rows) {
    const met = r.checks ? `${Math.round((100 * r.passed) / r.checks)}% (${r.passed} of ${r.checks})` : "no checks";
    say(`${cell(r.model, w)}${cell(String(r.runs), 7)}${cell(met, 18)}${cell(r.asked ? `${r.answered} of ${r.asked}` : "not asked", 16)}${r.ms ? `${(r.ms / 1000).toFixed(1)} s` : ""}`);
  }
}

async function talk(args: string[]): Promise<void> {
  const p = parse(args, ["--patient", "--every-turn", "--keep-here"], ["--model", "--repeat", "--off"]);
  const off = p.values.get("--off");
  if (off !== undefined && !["mark", "written", "ask"].includes(off)) throw new Trouble("--off is mark, written or ask.");
  const exe = mustHave();
  const ids = pick(p.words.length ? p.words : ["quick"]);
  const repeat = count(p, "--repeat", 1, 10);
  const asked = p.values.get("--model")?.split(",").filter(Boolean);
  const now = chosen();
  if (!asked && !now.id) throw new Trouble(`The toy uses ${now.text}. Name a model from ${me("models list")} with --model.`);
  // The usual order is called toy by the simulator.
  const models = (asked ?? [now.id]).map((id) => (id === "default" ? "toy" : id));
  const plan = batches(models);
  say(`${ids.length} conversation${ids.length === 1 ? "" : "s"} with ${models.join(", ")}${repeat > 1 ? `, ${repeat} times each` : ""}.`);
  const before = new Set(headFiles());
  const was = running("model");
  let failed = false;
  try {
    for (const b of plan) {
      if (b.entry) await startModel(b.entry);
      const code = await run(exe, ["--scenarios", ids.join(","), "--scenario-llm", b.llm.join(","), "--scenario-repeat", String(repeat), ...b.options,
        ...(process.env.SMART_TOY_DATA ? ["--storage", DATA] : []),
        ...(p.on.has("--patient") ? ["--scenario-patient"] : []), ...(p.on.has("--every-turn") ? ["--scenario-every-turn"] : []),
        ...(off ? ["--scenario-off", off] : []),
        ...(p.on.has("--keep-here") ? ["--cloud-marks", "off"] : [])]);
      if (code === 130) throw new Trouble("Stopped.");
      if (code) failed = true;
    }
  } finally {
    // The local model is again what it was, also for an open simulator.
    if (running("model")?.what !== was?.what) {
      if (was) await startModel(local(was.what));
      else await stop("model");
    }
  }
  say();
  show(headFiles().filter((f) => !before.has(f)).map((f) => readJson<Head>(join(HEADS, f), { id: "", at: "" })));
  say(`Line by line: the simulator's Conversations page, or files in ${join(DATA, "runs")}.`);
  if (failed) throw new Trouble("Some conversations did not get to their end; see above.");
}

function results(args: string[]): void {
  const p = parse(args, [], ["--days"]);
  const since = Date.now() - count(p, "--days", 7, 3650) * 86_400_000;
  const heads = headFiles().filter((f) => statSync(join(HEADS, f)).mtimeMs >= since).map((f) => readJson<Head>(join(HEADS, f), { id: "", at: "" }));
  const wanted = p.words.length ? new Set(pick(p.words)) : null;
  show(heads.filter((h) => !wanted || wanted.has(h.scenario?.id ?? "")));
  say("Models that played different conversations, or different builds, are not comparable: the Conversations page compares like with like.");
}

export async function test(args: string[]): Promise<void> {
  const [what = "code", ...rest] = args;
  if (what === "list") {
    const { scenarios, sets } = conversations();
    say("Tests of the code (smart-toy test code runs them all):");
    for (const [id, title] of Object.entries(CODE)) say(`  ${cell(id, 22)}${title}`);
    say("\nSets of conversations, for smart-toy test talk:");
    for (const s of sets) say(`  ${cell(s.id, 22)}${cell(`${s.scenarios.length} talks`, 10)}${s.title}`);
    say("\nSingle conversations:");
    for (const s of scenarios) say(`  ${cell(s.id, 22)}${cell(`${s.turns.length} lines`, 10)}${s.title}`);
    return;
  }
  if (what === "talk") return talk(rest);
  if (what === "results") return results(rest);
  const list = what === "code" ? (Object.keys(CODE) as Code[]) : args;
  const unknown = list.find((w) => !isCode(w));
  if (unknown) throw new Trouble(`There is no test "${unknown}". ${me("test list")} shows them.`);
  // All of them, also after a failure: one run shows everything that is wrong.
  const bad: string[] = [];
  for (const w of list as Code[]) {
    say(`\n== ${CODE[w]}`);
    try {
      await code(w);
    } catch (e) {
      if (!(e instanceof Trouble)) throw e;
      say(e.message);
      bad.push(w);
    }
  }
  if (bad.length) throw new Trouble(`Failed: ${bad.join(", ")}.`);
  say(`\nAll passed: ${list.join(", ")}.`);
}

