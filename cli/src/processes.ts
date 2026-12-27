// The programs this command started: which ones still run, and stopping them.
import { rmSync } from "node:fs";
import { join } from "node:path";
import { ask, DATA, readJson, sleep, WINDOWS, writeJson } from "./base.ts";

export type Kind = "model" | "sim" | "web";

export interface Started {
  pid: number;
  port: number;
  /** markOf when it started. */
  mark: string;
  at: string;
  /** Which model or build. */
  what: string;
}

const file = (kind: Kind): string => join(DATA, "cli", `${kind}.json`);
export const logOf = (kind: Kind): string => join(DATA, "logs", `${kind}.log`);

/**
 * What tells a running process from a later one with the same number: when it
 * started, or on Windows its program. "" when there is none.
 */
export function markOf(pid: number): string {
  if (!Number.isInteger(pid) || pid <= 0) return "";
  if (WINDOWS) return /^"([^"]+)"/.exec(ask("tasklist.exe", ["/FI", `PID eq ${pid}`, "/FO", "CSV", "/NH"]).out.trim())?.[1] ?? "";
  const m = /^(\S+)\s+(.+)$/.exec(ask("ps", ["-o", "stat=,lstart=", "-p", String(pid)], { env: { LC_ALL: "C" } }).out.trim());
  return m && !m[1]?.startsWith("Z") ? (m[2] ?? "") : "";
}

/** Linux works the start time out from the clock, so it can be a second off. */
export const sameMark = (a: string, b: string): boolean =>
  a !== "" && b !== "" && (WINDOWS ? a.toLowerCase() === b.toLowerCase() : Math.abs(Date.parse(a) - Date.parse(b)) <= 2000);

export function remember(kind: Kind, s: Omit<Started, "at" | "mark">): void {
  writeJson(file(kind), { ...s, mark: markOf(s.pid), at: new Date().toISOString() } satisfies Started);
}

/** What this command started and still runs. */
export function running(kind: Kind): Started | null {
  const s = readJson<Started | null>(file(kind), null);
  if (!s) return null;
  if (sameMark(markOf(s.pid), s.mark)) return s;
  rmSync(file(kind), { force: true });
  return null;
}

export async function ended(pid: number, ms: number): Promise<boolean> {
  for (const until = Date.now() + ms; ; await sleep(200)) {
    if (!markOf(pid)) return true;
    if (Date.now() >= until) return false;
  }
}

/** Ends it together with what it started. */
export async function stop(kind: Kind): Promise<Started | null> {
  const s = running(kind);
  if (!s) return null;
  if (WINDOWS) ask("taskkill.exe", ["/PID", String(s.pid), "/T", "/F"]);
  else {
    // It leads its own group (background() detaches it).
    const signal = (name: NodeJS.Signals): void => {
      try {
        process.kill(-s.pid, name);
      } catch {
        // Gone already.
      }
    };
    signal("SIGTERM");
    if (!(await ended(s.pid, 5000))) signal("SIGKILL");
  }
  await ended(s.pid, 5000);
  forget(kind);
  return s;
}

export const forget = (kind: Kind): void => rmSync(file(kind), { force: true });

/** Status of a GET to this computer, 0 without an answer. */
export async function answers(url: string, timeoutMs = 1500): Promise<{ status: number; body: string }> {
  try {
    const r = await fetch(url, { signal: AbortSignal.timeout(timeoutMs), redirect: "manual" });
    return { status: r.status, body: await r.text() };
  } catch {
    return { status: 0, body: "" };
  }
}
