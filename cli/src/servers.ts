// Local model servers: llama.cpp's llama-server, Neutrino-2's fermion, Ollama.
// One at a time: two models do not fit on a laptop's graphics card.
import { createHash } from "node:crypto";
import { createReadStream, createWriteStream, existsSync, mkdirSync, readdirSync, readFileSync, renameSync, rmSync, statSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname, join, resolve } from "node:path";
import { Readable, Transform } from "node:stream";
import { pipeline } from "node:stream/promises";
import { ask, background, DATA, lastLines, MAC, me, must, ROOT, say, size, sleep, tool, Trouble, which, WINDOWS } from "./base.ts";
import { baseOf, catalogue, type Entry, GGUF_DIR, local, PORTS, saveSettings, settings } from "./models.ts";
import { answers, logOf, markOf, remember, running, stop } from "./processes.ts";

const EXE = WINDOWS ? ".exe" : "";
const BIN = join(DATA, "llm", "bin");

export function llamaServer(): string {
  const own = join(BIN, `llama-server${EXE}`);
  return existsSync(own) ? own : which("llama-server");
}
export const llamaVersion = (): string => {
  const f = join(BIN, "VERSION.txt");
  return existsSync(f) ? readFileSync(f, "utf8").trim() : "";
};

/** The fermion program, in the folder given at install or where it usually is. */
export function fermion(dir = settings().fermionDir): string {
  const program = WINDOWS ? join("Scripts", "fermion.exe") : join("bin", "fermion");
  // Our own folder, or one beside the repository (C:\Workspaces\neutrino-2).
  for (const d of dir ? [dir] : [join(DATA, "llm", "fermion"), resolve(ROOT, "..", "neutrino-2")]) {
    if (!existsSync(d)) continue;
    // The environment itself, or a folder with one in it.
    const inside = readdirSync(d, { withFileTypes: true }).filter((e) => e.isDirectory()).map((e) => join(d, e.name));
    for (const env of [d, ...inside]) if (existsSync(join(env, program))) return join(env, program);
  }
  return "";
}

/** The Python of fermion's environment. */
const pythonOf = (program: string): string => join(dirname(program), `python${EXE}`);
const versionOf = (program: string): string =>
  ask(pythonOf(program), ["-I", "-c", "import importlib.metadata as m; print(m.version('fermion-research'))"]).out.trim();
const wantedFermion = (): string => catalogue().find((m) => m.engine === "fermion")?.version ?? "";

/** An environment made by uv has no pip of its own. */
async function pip(python: string, what: string, args: string[]): Promise<void> {
  if (ask(python, ["-m", "pip", "--version"]).ok) return must(what, python, ["-m", "pip", "install", ...args]);
  if (which("uv")) return must(what, "uv", ["pip", "install", "--python", python, ...args]);
  throw new Trouble(`${python} has no pip, and uv is not installed.`);
}

/** Total memory of the NVIDIA card in MiB, 0 without one. */
const cardMemory = (): number =>
  Number(/\d+/.exec(ask(WINDOWS ? "nvidia-smi.exe" : "nvidia-smi", ["--query-gpu=memory.total", "--format=csv,noheader,nounits"]).out)?.[0] ?? 0);

const modelFile = (m: Entry): string => join(GGUF_DIR, m.file ?? "");

/** What `models list` says about a local model. */
export function installed(m: Entry): boolean {
  if (m.engine === "llamacpp") return existsSync(modelFile(m));
  if (m.engine === "fermion") return fermion() !== "";
  return true;
}

/** What answers at an address: the names of its models, or null for no model server. */
export async function served(base: string): Promise<string[] | null> {
  const r = await answers(`${base}/v1/models`, 3000);
  if (r.status !== 200) return null;
  try {
    const list = (JSON.parse(r.body) as { data?: { id?: unknown }[] }).data ?? [];
    return list.map((m) => String(m.id ?? "")).filter(Boolean);
  } catch {
    return null;
  }
}

// ------------------------------------------------------------------- downloads
async function sha256(file: string): Promise<string> {
  const hash = createHash("sha256");
  await pipeline(createReadStream(file), hash);
  return hash.digest("hex");
}

/** Hugging Face now and then refuses a machine that asks a lot, for a moment: ask up to four times. */
async function request(url: string, headers: Record<string, string>): Promise<Response> {
  for (let wait = 2; ; wait *= 2) {
    const r = await fetch(url, { headers });
    if (wait > 8 || ![403, 408, 429, 500, 502, 503, 504].includes(r.status)) return r;
    await r.body?.cancel();
    say(`  The server answered ${r.status}; asking again in ${wait} seconds.`);
    await sleep(wait * 1000);
  }
}

/** Goes on where a stopped download ended. */
export async function download(url: string, to: string, expected: { bytes?: number; sha256?: string } = {}): Promise<void> {
  mkdirSync(dirname(to), { recursive: true });
  const part = `${to}.part`;
  const finish = async (): Promise<void> => {
    if (expected.bytes && statSync(part).size !== expected.bytes) throw new Trouble("The download is not complete. Run the same command again to go on.");
    if (expected.sha256 && (await sha256(part)) !== expected.sha256) {
      rmSync(part);
      throw new Trouble("The downloaded file is not the expected one (its checksum differs), so it was removed.");
    }
    renameSync(part, to);
  };
  let have = existsSync(part) ? statSync(part).size : 0;
  if (expected.bytes && have > expected.bytes) {
    rmSync(part);
    have = 0;
  }
  if (!expected.bytes || have < expected.bytes) {
    const r = await request(url, have ? { range: `bytes=${have}-` } : {});
    // 416: nothing is missing any more, only the end of the work.
    if (r.status === 416 && have) return finish();
    if (!r.ok || !r.body) throw new Trouble(`The download was refused (${r.status}): ${url}`);
    if (r.status !== 206) have = 0;
    const total = have + Number(r.headers.get("content-length") ?? 0);
    let shown = 0;
    let got = have;
    const progress = new Transform({
      transform(chunk: Buffer, _encoding, next) {
        got += chunk.length;
        if (Date.now() - shown > (process.stdout.isTTY ? 500 : 15_000)) {
          shown = Date.now();
          const line = `  ${size(got)}${total ? ` of ${size(total)}` : ""}`;
          if (process.stdout.isTTY) process.stdout.write(`\r${line}   `);
          else say(line);
        }
        next(null, chunk);
      },
    });
    try {
      await pipeline(Readable.fromWeb(r.body as import("node:stream/web").ReadableStream), progress, createWriteStream(part, { flags: have ? "a" : "w" }));
    } catch (e) {
      throw new Trouble(`The download stopped (${(e as Error).message}). Run the same command again to go on from there.`);
    }
    if (process.stdout.isTTY) process.stdout.write("\n");
  }
  return finish();
}

// ------------------------------------------------------------------- install, update, remove
export type Gpu = "cpu" | "vulkan" | "cuda";

/** The graphics-card build where there is a card. The Mac build always uses it. */
const usualGpu = (): Gpu => (WINDOWS && ask("nvidia-smi.exe", ["-L"]).ok ? "vulkan" : "cpu");

async function installLlama(gpu: Gpu): Promise<void> {
  await tool("get-llm", ["-Engine", "llamacpp", "-Gpu", gpu, "-NoModel"], ["--engine", "llamacpp", "--no-model"]);
}

const TORCH = "https://download.pytorch.org/whl/cu126";
const TORCH_50 = "https://download.pytorch.org/whl/cu128";

async function installFermion(dir: string): Promise<void> {
  const found = fermion(dir || undefined);
  if (found) {
    say(`Neutrino-2's program is already there: ${found}`);
  } else {
    const env = dir || join(DATA, "llm", "fermion");
    const python = WINDOWS ? which("py") || which("python") : ["python3.13", "python3.12", "python3.11", "python3.10", "python3"].map(which).find(Boolean);
    if (!python) throw new Trouble("Neutrino-2 needs Python 3.10 to 3.14 from python.org.");
    const version = ask(python, ["-c", "import sys; print('%d.%d' % sys.version_info[:2])"]).out.trim();
    if (!/^3\.1[0-4]$/.test(version)) throw new Trouble(`Neutrino-2 needs Python 3.10 to 3.14; ${python} is ${version || "not working"}.`);
    say(`Installing into its own Python environment, ${env}`);
    await must("Making the Python environment", python, ["-m", "venv", env]);
    const own = join(env, WINDOWS ? "Scripts" : "bin", `python${EXE}`);
    if (WINDOWS) {
      // Before fermion: plain "pip install torch" on Windows cannot use the card.
      const card = ask("nvidia-smi.exe", ["--query-gpu=name", "--format=csv,noheader"]).out;
      await pip(own, "Installing PyTorch", ["torch", "--index-url", /RTX 50\d\d/.test(card) ? TORCH_50 : TORCH]);
    }
    await pip(own, "Installing fermion", [`fermion-research==${wantedFermion()}`]);
  }
  if (dir) saveSettings({ ...settings(), fermionDir: resolve(dir) });
  say("Its 4.8 GB of weights are downloaded the first time it starts.");
}

export async function install(id: string, gpu: Gpu | "", dir: string): Promise<void> {
  const m = local(id);
  if (m.engine === "server") throw new Trouble(`${id} is a server on another computer; nothing is installed here.`);
  if (m.engine === "ollama") {
    if (!which("ollama")) throw new Trouble("Ollama is not installed: https://ollama.com/download");
    await must("ollama pull", "ollama", ["pull", m.alias]);
  } else if (m.engine === "fermion") {
    await installFermion(dir);
  } else {
    if (!llamaServer()) await installLlama(gpu || usualGpu());
    if (existsSync(modelFile(m))) say(`${m.name} is already here.`);
    else {
      if (!m.url) throw new Trouble(`${m.file} is not there and there is no address to download it from.`);
      say(`Downloading ${m.name} (${size(m.bytes ?? 0)})`);
      await download(m.url, modelFile(m), m);
    }
  }
  say(`${id} is ready. ${me(`models use ${id}`)} makes the toy ask it.`);
}

/** Any .gguf file on Hugging Face or elsewhere; its id is the file's name. */
export async function installFile(url: string, gpu: Gpu | ""): Promise<void> {
  const file = decodeURIComponent(new URL(url).pathname.split("/").pop() ?? "");
  if (!/^[\w.-]+\.gguf$/.test(file)) throw new Trouble("Give the address of a .gguf file.");
  if (/-\d{5}-of-\d{5}\.gguf$/.test(file)) throw new Trouble("This model is in several files; choose one that is in a single file.");
  if (!llamaServer()) await installLlama(gpu || usualGpu());
  // On Hugging Face /blob/ is the page about the file.
  if (!existsSync(join(GGUF_DIR, file))) await download(url.replace("/blob/", "/resolve/"), join(GGUF_DIR, file));
  const id = file.slice(0, -5);
  say(`${id} is ready. ${me(`models use ${id}`)} makes the toy ask it.`);
}

/** Newer server programs. The models themselves do not change. */
export async function update(gpu: Gpu | ""): Promise<void> {
  const was = running("model");
  if (existsSync(join(BIN, `llama-server${EXE}`))) {
    const before = llamaVersion();
    const kind = gpu || (["vulkan", "cuda"] as const).find((g) => before.endsWith(g)) || (before ? "cpu" : usualGpu());
    if (was) await stop("model");
    const old = `${BIN}.old`;
    rmSync(old, { recursive: true, force: true });
    try {
      renameSync(BIN, old);
    } catch {
      throw new Trouble(`llama-server is in use by something ${me("models stop")} did not start. Close it and try again.`);
    }
    try {
      await installLlama(kind);
      rmSync(old, { recursive: true, force: true });
    } catch (e) {
      // The old one goes back.
      rmSync(BIN, { recursive: true, force: true });
      renameSync(old, BIN);
      throw e;
    }
    say(`llama.cpp: ${before || "unknown version"} -> ${llamaVersion() || "new version"}`);
  } else if (llamaServer()) say(`llama-server is not ours (${llamaServer()}): update it where it came from${MAC ? ", with brew upgrade llama.cpp" : ""}.`);
  const f = fermion();
  if (f) {
    // Not simply the newest: the start for 8 GB cards fits one version.
    const has = versionOf(f), wanted = wantedFermion();
    if (has === wanted) say(`fermion ${has} is the version the toy was tried with.`);
    else {
      if (running("model")) await stop("model");
      await pip(pythonOf(f), "Updating fermion", [`fermion-research==${wanted}`]);
      say(`fermion: ${has || "unknown version"} -> ${wanted}`);
    }
  }
  if (!f && !llamaServer()) say(`No local model server is installed. ${me("models install gemma-3-4b")} gets one.`);
  if (was) await start(local(was.what));
}

export async function remove(id: string): Promise<void> {
  const s = settings();
  if (s.servers.some((x) => x.id === id)) {
    saveSettings({ ...s, servers: s.servers.filter((x) => x.id !== id) });
    return say(`${id} is off the list.`);
  }
  const m = local(id);
  if (m.engine !== "llamacpp") throw new Trouble(m.engine === "ollama" ? `Use: ollama rm ${m.alias}` : `Delete its folder yourself: ${dirname(dirname(fermion())) || "it is not installed"}`);
  if (!existsSync(modelFile(m))) throw new Trouble(`${id} is not installed.`);
  if (running("model")?.what === id) await stop("model");
  const bytes = statSync(modelFile(m)).size;
  rmSync(modelFile(m));
  say(`${id} is deleted, ${size(bytes)} freed.`);
}

// ------------------------------------------------------------------- start
/** With an Intel chip and a real card, llama.cpp would share the model out and be as slow as the chip. */
export function discreteDevice(list: string): string {
  const devices = [...list.matchAll(/^\s+(\S+):\s+(.+?)\s+\(\d+ MiB/gm)];
  if (devices.length < 2) return "";
  return devices.find((d) => /NVIDIA|GeForce|RTX|Quadro|Radeon RX|Radeon Pro|Arc\(TM\) [AB]/.test(d[2] ?? ""))?.[1] ?? "";
}

function command(m: Entry): { program: string; args: string[]; env?: Record<string, string>; patienceSec: number } {
  if (m.engine === "fermion") {
    const program = fermion();
    if (!program) throw new Trouble(`Neutrino-2 is not installed: ${me("models install neutrino-2")}`);
    const env = { PYTHONUTF8: "1" };
    const memory = WINDOWS ? cardMemory() : 0;
    if (memory && memory < 10_000) {
      const has = versionOf(program), wanted = wantedFermion();
      if (has !== wanted) throw new Trouble(`On a card with 8 GB Neutrino-2 needs fermion ${wanted}; ${has || "another version"} is installed. ${me("models update")} changes it.`);
      return { program: pythonOf(program), args: [join(ROOT, "cli", "neutrino-8gb.py"), "--ctx", "8k", "--parallel", "1", "--port", String(PORTS.fermion)], env, patienceSec: 3600 };
    }
    // Without thinking: a child does not wait for it. The first start downloads the weights.
    return { program, args: ["serve", "neutrino-2", "--effort", "none", "--port", String(PORTS.fermion)], env, patienceSec: 3600 };
  }
  if (m.engine === "ollama") return { program: "ollama", args: ["serve"], patienceSec: 30 };
  const program = llamaServer();
  if (!program || !existsSync(modelFile(m))) throw new Trouble(`${m.id} is not installed: ${me(`models install ${m.id}`)}`);
  const lib = { LD_LIBRARY_PATH: [dirname(program), process.env.LD_LIBRARY_PATH].filter(Boolean).join(":") };
  const listed = ask(program, ["--list-devices"], { env: WINDOWS ? {} : lib });
  const device = discreteDevice(`${listed.out}\n${listed.err}`);
  const cores = availableParallelism();
  // -c: room for the instructions and the talk; --jinja: the model's own chat format.
  const args = ["-m", modelFile(m), "--alias", m.alias, "-c", "8192", "--host", "127.0.0.1", "--port", String(PORTS.llamacpp),
    "-t", String(cores > 4 ? Math.floor(cores / 2) : cores), "--jinja", "-ngl", "99", ...(device ? ["--device", device] : [])];
  return { program, args, ...(WINDOWS ? {} : { env: lib }), patienceSec: 180 };
}

const ready = async (m: Entry): Promise<boolean> => {
  const base = baseOf(m);
  // llama-server lists its model before it is loaded; its /health says when it is.
  if (m.engine === "llamacpp" && (await answers(`${base}/health`)).status !== 200) return false;
  return (await served(base)) !== null;
};

/** Runs m, and nothing else of ours. Says what it did. */
export async function start(m: Entry): Promise<void> {
  const base = baseOf(m);
  if (m.engine === "server") {
    if ((await served(base)) === null) throw new Trouble(`${m.id} does not answer at ${base}. Start it on its own computer.`);
    return say(`${m.id} answers at ${base}.`);
  }
  const ours = running("model");
  if (ours?.what === m.id && (await ready(m))) return say(`${m.id} already runs on ${base}.`);
  if (ours) {
    say(`Stopping ${ours.what} first: one local model at a time.`);
    await stop("model");
  }
  const there = await served(base);
  if (there) {
    // Started by hand, by run-sim or, for Ollama, by itself.
    if (m.engine === "ollama" || there.includes(m.alias)) return say(`${m.id} already answers on ${base}; using it.`);
    throw new Trouble(`Another model server (${there.join(", ") || "no model"}) is on ${base}, not started by this command. Stop it first.`);
  }
  if ((await answers(base)).status) throw new Trouble(`Something else answers on ${base}. Stop it first.`);
  const c = command(m);
  const log = logOf("model");
  const pid = await background(c.program, c.args, log, c.env ? { env: c.env } : {});
  remember("model", { pid, port: Number(new URL(base).port), what: m.id });
  say(`Starting ${m.id} on ${base} (process ${pid}). Log: ${log}`);
  if (m.engine === "fermion") say("The first start downloads 4.8 GB and can take a long time.");
  const until = Date.now() + c.patienceSec * 1000;
  for (let told = Date.now(); !(await ready(m)); await sleep(500)) {
    if (!markOf(pid)) {
      running("model");  // forgets it
      throw new Trouble(`${m.id} stopped while starting:\n${lastLines(log, 12)}`);
    }
    if (Date.now() > until) throw new Trouble(`${m.id} is still not ready. It goes on starting; see ${me("models logs")}.`);
    if (Date.now() - told > 30_000) {
      told = Date.now();
      say(`  still starting. ${lastLines(log, 1).split("\r").pop()?.slice(0, 120) ?? ""}`);
    }
  }
  say(`${m.id} is ready.`);
}
