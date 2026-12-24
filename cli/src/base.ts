// Where things are, talking to the person, and running programs.
import { spawn, spawnSync } from "node:child_process";
import { closeSync, existsSync, mkdirSync, openSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { createInterface } from "node:readline/promises";
import { fileURLToPath } from "node:url";

export const WINDOWS = process.platform === "win32";
export const MAC = process.platform === "darwin";
export const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..");
/** The toy's data: models, voices, memory. SMART_TOY_DATA is for tests. */
export const DATA = resolve(process.env.SMART_TOY_DATA || join(ROOT, ".toy-sim"));
export const REPO = "a-tsygankov/smart-toy";

/** A problem to tell the person about in one or two lines, without a stack. */
export class Trouble extends Error {}

export const say = (line = ""): void => console.log(line);
export const cell = (text: string, width: number): string => text.padEnd(width - 1) + " ";
export const size = (bytes: number): string => (bytes >= 1e9 ? `${(bytes / 1e9).toFixed(1)} GB` : `${Math.max(1, Math.round(bytes / 1e6))} MB`);
export const sleep = (ms: number): Promise<void> => new Promise((done) => setTimeout(done, ms));

/** How to type a command here, for hints. */
export const me = (words: string): string => `${WINDOWS ? ".\\smart-toy" : "./smart-toy.sh"} ${words}`;

export function readJson<T>(file: string, fallback: T): T {
  try {
    return JSON.parse(readFileSync(file, "utf8")) as T;
  } catch {
    return fallback;
  }
}

/** Written whole or not at all, and readable by its owner only. */
export function writeJson(file: string, value: unknown): void {
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(`${file}.part`, `${JSON.stringify(value)}\n`, { mode: 0o600 });
  renameSync(`${file}.part`, file);
}

export interface RunOptions {
  cwd?: string;
  env?: Record<string, string>;
}

/**
 * Without PSModulePath on Windows: started from PowerShell 7, it makes
 * powershell.exe load that version's modules, and Expand-Archive fails.
 * PowerShell sets its own when there is none.
 */
function environment(extra?: Record<string, string>): NodeJS.ProcessEnv {
  const env: NodeJS.ProcessEnv = { ...process.env, ...extra };
  if (WINDOWS) for (const name of Object.keys(env)) if (name.toLowerCase() === "psmodulepath") delete env[name];
  return env;
}

/** Runs a program with its output on the screen; its exit code. */
export function run(program: string, args: string[], options: RunOptions = {}): Promise<number> {
  return new Promise((done, fail) => {
    const child = spawn(program, args, { cwd: options.cwd ?? ROOT, env: environment(options.env), stdio: "inherit" });
    // Ctrl+C goes to the program too; it decides how to end.
    const wait = (): void => {};
    process.on("SIGINT", wait);
    child.on("error", (e: NodeJS.ErrnoException) => {
      process.off("SIGINT", wait);
      fail(e.code === "ENOENT" ? new Trouble(`${program} was not found. ${me("doctor")} lists what is needed.`) : e);
    });
    child.on("exit", (code, signal) => {
      process.off("SIGINT", wait);
      done(code ?? (signal ? 130 : 1));
    });
  });
}

/** The same, but anything other than success ends the command. */
export async function must(what: string, program: string, args: string[], options: RunOptions = {}): Promise<void> {
  const code = await run(program, args, options);
  if (code !== 0) throw new Trouble(`${what} failed (exit code ${code}).`);
}

/** Runs a program quietly. ok is false when it is missing, too. */
export function ask(program: string, args: string[], options: RunOptions & { timeoutMs?: number } = {}): { ok: boolean; out: string; err: string } {
  const r = spawnSync(program, args, {
    cwd: options.cwd ?? ROOT,
    env: environment(options.env),
    encoding: "utf8",
    timeout: options.timeoutMs ?? 30_000,
    maxBuffer: 64 << 20,
    windowsHide: true,
  });
  return { ok: r.status === 0, out: r.stdout ?? "", err: r.stderr || (r.error ? r.error.message : "") };
}

/** Full path of a program on PATH, or "". */
export function which(program: string): string {
  const r = WINDOWS ? ask("where.exe", [program]) : ask("/bin/sh", ["-c", 'command -v "$1"', "sh", program]);
  return r.ok ? (r.out.split(/\r?\n/)[0] ?? "").trim() : "";
}

/** npm is npm.cmd on Windows, which only cmd.exe can start. The arguments are ours, never typed. */
export const npm = (args: string[], cwd: string): Promise<void> =>
  WINDOWS ? must(`npm ${args.join(" ")}`, "cmd.exe", ["/d", "/s", "/c", "npm", ...args], { cwd }) : must(`npm ${args.join(" ")}`, "npm", args, { cwd });

/** One of the download scripts in toy/tools, in this system's language. */
export function tool(name: string, windowsArgs: string[], otherArgs: string[]): Promise<void> {
  const file = join(ROOT, "toy", "tools", name + (WINDOWS ? ".ps1" : ".sh"));
  return WINDOWS
    ? must(name, "powershell.exe", ["-NoProfile", "-ExecutionPolicy", "Bypass", "-File", file, ...windowsArgs])
    : must(name, "bash", [file, ...otherArgs]);
}

/** Starts a program that goes on after this command. Its output goes to log. */
export function background(program: string, args: string[], log: string, options: RunOptions = {}): Promise<number> {
  mkdirSync(dirname(log), { recursive: true });
  const out = openSync(log, "w");
  return new Promise((done, fail) => {
    const child = spawn(program, args, {
      cwd: options.cwd ?? ROOT,
      env: environment(options.env),
      detached: true,
      windowsHide: true,
      stdio: ["ignore", out, out],
    });
    child.on("error", (e) => {
      closeSync(out);
      fail(new Trouble(`Could not start ${program}: ${e.message}`));
    });
    child.on("spawn", () => {
      closeSync(out);
      child.unref();
      done(child.pid ?? 0);
    });
  });
}

export async function question(text: string): Promise<string> {
  if (!process.stdin.isTTY) return "";
  const io = createInterface({ input: process.stdin, output: process.stdout });
  try {
    return (await io.question(text)).trim();
  } finally {
    io.close();
  }
}

export function lastLines(file: string, count: number): string {
  if (!existsSync(file)) return "";
  return readFileSync(file, "utf8").trimEnd().split(/\r?\n/).slice(-count).join("\n");
}

/** Splits what was typed into known options and the rest, in order. */
export interface Parsed {
  words: string[];
  on: Set<string>;
  values: Map<string, string>;
  /** Unknown options and everything after "--", for toy-sim. */
  rest: string[];
}
export function parse(args: string[], flags: string[], valued: string[] = [], passOn = false): Parsed {
  const p: Parsed = { words: [], on: new Set(), values: new Map(), rest: [] };
  for (let i = 0; i < args.length; i++) {
    const a = args[i] ?? "";
    if (a === "--") {
      if (!passOn) throw new Trouble("Nothing can be passed on after -- here.");
      p.rest.push(...args.slice(i + 1));
      break;
    }
    const eq = a.startsWith("--") ? a.indexOf("=") : -1;
    const name = eq > 0 ? a.slice(0, eq) : a;
    if (flags.includes(a)) p.on.add(a);
    else if (valued.includes(name)) {
      const v = eq > 0 ? a.slice(eq + 1) : args[++i];
      if (v === undefined || (eq < 0 && v.startsWith("--"))) throw new Trouble(`${name} needs a value.`);
      p.values.set(name, v);
    } else if (passOn && (a.startsWith("--") || p.rest.length)) p.rest.push(a);
    else if (a.startsWith("-")) throw new Trouble(`Unknown option ${a}. See ${me("help")}.`);
    else p.words.push(a);
  }
  return p;
}
export function count(p: Parsed, name: string, fallback: number, most: number): number {
  const v = p.values.get(name);
  if (v === undefined) return fallback;
  if (!/^\d+$/.test(v) || Number(v) < 1 || Number(v) > most) throw new Trouble(`${name} takes a number from 1 to ${most}.`);
  return Number(v);
}
