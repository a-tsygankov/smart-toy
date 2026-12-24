// Which language models there are, and which one the toy asks.
//
// The choice is the simulator's own (.toy-sim/llm.json, sim_models.hpp): the
// page's "Change model" and this command change the same one. An online choice
// is asked first with the others behind it; a local one or a server is asked
// alone. The file may hold a server's key, which is never shown.
import { existsSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { DATA, me, readJson, ROOT, Trouble, writeJson } from "./base.ts";

export type Engine = "llamacpp" | "fermion" | "ollama" | "server";

export interface Entry {
  id: string;
  name: string;
  engine: Engine;
  /** The name its server gives it, "" for whatever the server has. */
  alias: string;
  note: string;
  bytes?: number;
  file?: string;
  url?: string;
  sha256?: string;
  /** The fermion-research version it was tried with. */
  version?: string;
  default?: boolean;
  /** Address of the server, for "server". */
  base?: string;
}

export const PORTS = { llamacpp: 8080, fermion: 8000, ollama: 11434 } as const;
export const ONLINE = ["groq", "cloudflare", "openrouter", "gemini"] as const;
export const GGUF_DIR = join(DATA, "llm", "models");

/** What this command keeps for itself. */
export interface Settings {
  servers: { id: string; base: string; model: string }[];
  /** Where Neutrino-2's Python environment is, when not in .toy-sim. */
  fermionDir?: string;
  /** The llama.cpp model started beside online ones, as their backup. */
  backup?: string;
}
const settingsFile = join(DATA, "cli", "settings.json");
export const settings = (): Settings => ({ servers: [], ...readJson<Partial<Settings>>(settingsFile, {}) });
export const saveSettings = (s: Settings): void => writeJson(settingsFile, s);

type Listed = Omit<Entry, "alias"> & { alias?: string };
export const catalogue = (): Entry[] =>
  readJson<{ models: Listed[] }>(join(ROOT, "cli", "models.json"), { models: [] }).models.map((m) => ({ ...m, alias: m.alias ?? m.id }));

/** The catalogue, other .gguf files in the models folder, and added servers. */
export function localModels(): Entry[] {
  const list = catalogue();
  const known = new Set(list.map((m) => m.file));
  const files = existsSync(GGUF_DIR) ? readdirSync(GGUF_DIR).filter((f) => f.endsWith(".gguf") && !known.has(f)) : [];
  for (const f of files.sort()) {
    const id = f.slice(0, -5);
    list.push({ id, name: id, engine: "llamacpp", alias: id, file: f, note: "Added by hand." });
  }
  for (const s of settings().servers) list.push({ id: s.id, name: s.model || "whatever it has loaded", engine: "server", alias: s.model, base: s.base, note: s.base });
  return list;
}

export interface Online {
  provider: string;
  model: string;
}

/** "gemini", "groq/openai/gpt-oss-20b", or null for anything else. */
export function online(id: string): Online | null {
  const at = id.indexOf("/");
  const provider = at < 0 ? id : id.slice(0, at);
  return (ONLINE as readonly string[]).includes(provider) ? { provider, model: at < 0 ? "" : id.slice(at + 1) } : null;
}

export function local(id: string): Entry {
  if (id.startsWith("ollama/") && id.length > 7) {
    const name = id.slice(7);
    return { id, name, engine: "ollama", alias: name, note: "In Ollama." };
  }
  const found = localModels().find((m) => m.id === id);
  if (found) return found;
  throw new Trouble(`There is no model "${id}". ${me("models list")} shows them all; ${me("models list --online")} asks the online providers too.`);
}

export const baseOf = (m: Entry): string => (m.engine === "server" ? (m.base ?? "") : `http://127.0.0.1:${PORTS[m.engine]}`);

/** An address as the simulator keeps it: no / or /v1 at the end. */
export function cleanBase(address: string): string {
  const base = address.replace(/\/+$/, "").replace(/\/v1$/, "").replace(/\/+$/, "");
  let u: URL;
  try {
    u = new URL(base);
  } catch {
    throw new Trouble(`"${address}" is not an address like http://192.168.1.20:8080.`);
  }
  if (!/^https?:$/.test(u.protocol) || u.username || u.search || u.hash || /\s/.test(base)) throw new Trouble("Give a plain http:// or https:// address, without a name, password or ?.");
  return base;
}

// ------------------------------------------------------------------- the choice
export interface Choice {
  use: "own" | "online";
  base: string;
  model: string;
  key: string;
  first: string;
  firstModel: string;
}
export const choiceFile = join(DATA, "llm.json");

export function choice(): Choice {
  const c = readJson<Partial<Choice>>(choiceFile, {});
  const text = (v: unknown): string => (typeof v === "string" ? v : "");
  return { use: c.use === "own" && c.base ? "own" : "online", base: text(c.base), model: text(c.model), key: text(c.key), first: text(c.first), firstModel: text(c.firstModel) };
}

/** What choosing id makes of the present choice. "default" is the usual order. */
export function choose(id: string, now: Choice): Choice {
  if (id === "default") return { ...now, use: "online", first: "", firstModel: "" };
  const o = online(id);
  if (o) return { ...now, use: "online", first: o.provider, firstModel: o.model };
  const m = local(id);
  const base = baseOf(m);
  // A key belongs to the address it was typed for.
  return { ...now, use: "own", base, model: m.alias, key: base === now.base ? now.key : "" };
}

export interface Chosen {
  id: string;
  text: string;
  /** The model on this computer that has to run for it. */
  entry: Entry | null;
}

export function chosen(c: Choice = choice()): Chosen {
  if (c.use === "online") {
    if (!c.first) return { id: "default", text: "the usual order: online models first, the local one as backup", entry: null };
    const id = c.firstModel ? `${c.first}/${c.firstModel}` : c.first;
    return { id, text: `${id} first, then the others`, entry: null };
  }
  const entry = localModels().find((m) => baseOf(m) === c.base && (m.alias === c.model || !c.model || !m.alias));
  if (entry) return { id: entry.id, text: `${entry.id} only (${entry.engine === "server" ? entry.base : "on this computer"})`, entry };
  if (c.base === baseOf({ engine: "ollama" } as Entry) && c.model) return { id: `ollama/${c.model}`, text: `ollama/${c.model} only`, entry: local(`ollama/${c.model}`) };
  return { id: "", text: `the server chosen in the simulator's page (${c.base}${c.model ? `, ${c.model}` : ""}) only`, entry: null };
}
