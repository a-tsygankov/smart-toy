import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { ask, cell, count, DATA, lastLines, me, parse, question, ROOT, run, say, size, sleep, tool, Trouble, which, WINDOWS, MAC, must, writeJson } from "./base.ts";
import { deploy } from "./deploy.ts";
import { help } from "./help.ts";
import { catalogue, choice, choiceFile, choose, chosen, cleanBase, local, localModels, online, saveSettings, settings, baseOf } from "./models.ts";
import { type Kind, logOf, running, stop as stopProcess } from "./processes.ts";
import * as servers from "./servers.ts";
import * as sim from "./sim.ts";
import { test } from "./tests.ts";
import * as web from "./web.ts";

const GPUS = ["cpu", "vulkan", "cuda"];
function gpu(p: { values: Map<string, string> }): servers.Gpu | "" {
  const g = p.values.get("--gpu") ?? "";
  if (g && !GPUS.includes(g)) throw new Trouble("--gpu takes cpu, vulkan or cuda.");
  return g as servers.Gpu | "";
}

async function logs(kind: Kind, args: string[]): Promise<void> {
  const p = parse(args, ["--follow", "-f"], ["--lines"]);
  const file = logOf(kind);
  if (!existsSync(file)) throw new Trouble(`There is no log yet (${file}).`);
  say(lastLines(file, count(p, "--lines", 40, 100_000)));
  if (!p.on.size) return;
  let shown = readFileSync(file).length;
  for (;;) {
    await sleep(500);
    const now = readFileSync(file);
    if (now.length < shown) shown = 0;  // started again
    if (now.length > shown) process.stdout.write(now.subarray(shown));
    shown = now.length;
  }
}

// ------------------------------------------------------------------- models
function onlineModels(): { models: string[]; problems: string[] } {
  const r = ask(sim.mustHave(), ["--list-models", "--llm-local", "off"], { timeoutMs: 60_000 });
  if (/unknown option/.test(r.err)) throw new Trouble(`This simulator is too old to list online models: ${me("sim build")}`);
  const lines = r.out.split(/\r?\n/).filter(Boolean);
  return { models: lines.filter((l) => !l.startsWith("! ")), problems: lines.filter((l) => l.startsWith("! ")).map((l) => l.slice(2)) };
}

async function ollamaModels(): Promise<string[]> {
  return ((await servers.served("http://127.0.0.1:11434")) ?? []).map((n) => `ollama/${n}`);
}

async function list(withOnline: boolean): Promise<string[]> {
  const now = chosen().id;
  const ids: string[] = [];
  const line = (id: string, state: string, note: string): void => {
    ids.push(id);
    say(`${id === now ? "*" : " "}${cell(`${ids.length}`, 4)}${cell(id, 26)}${cell(state, 24)}${note}`);
  };
  say("On this computer or your network:");
  const up = running("model")?.what;
  for (const m of localModels()) {
    const state = m.engine === "server" ? "server" : up === m.id ? "running" : servers.installed(m) ? "installed" : `not installed, ${size(m.bytes ?? 0)}`;
    line(m.id, state, m.note);
  }
  for (const id of await ollamaModels()) line(id, "in Ollama", "");
  say("\nOnline (they get the child's words as text, never sound):");
  line("default", "", "The usual order: online models first, the local one as backup");
  if (!withOnline) {
    for (const o of ["gemini", "cloudflare", "groq", "openrouter"]) line(o, "", "Its best free model, if you have its key");
    say(`\n${me("models list --online")} asks each provider which models your keys give you.`);
  } else {
    const { models, problems } = onlineModels();
    for (const m of models) line(m, "", "");
    for (const p of problems) say(`      not available: ${p}`);
  }
  say(`\n* The toy asks ${chosen().text}.`);
  return ids;
}

/** Whether the keys on this computer reach an online choice; asks only for the list. */
function checkOnline(id: string): void {
  const o = online(id);
  if (!o || !sim.program()) return;
  const { models, problems } = onlineModels();
  const mine = models.filter((m) => m.startsWith(`${o.provider}/`));
  const problem = problems.find((p) => p.startsWith(`${o.provider}:`));
  if (problem) say(`${o.provider} does not answer now (${problem.slice(o.provider.length + 2)}); the toy goes on to the others meanwhile.`);
  else if (!mine.length) throw new Trouble(`There is no key for ${o.provider} on this computer (docs/simulators-and-models.md says where it goes). Nothing changed.`);
  else if (o.model && !mine.includes(id)) throw new Trouble(`${o.provider} does not offer "${o.model}". It has:\n  ${mine.join("\n  ")}\nNothing changed.`);
}

async function use(id: string): Promise<void> {
  const before = choice();
  const next = choose(id, before);
  checkOnline(id);
  const entry = id === "default" || online(id) ? null : local(id);
  const { up } = await sim.status();
  // First that it works, then the choice.
  if (entry) {
    if (!servers.installed(entry)) throw new Trouble(`${id} is not installed: ${me(`models install ${id}`)}`);
    if (up || entry.engine === "server") await servers.start(entry);
    if (entry.engine === "llamacpp") saveSettings({ ...settings(), backup: id });
  }
  if (up) {
    // The simulator owns the file while it runs. It fills in a saved key itself.
    const send = (c: typeof next): ReturnType<typeof sim.tell> =>
      sim.tell({ t: "llm-use", request: 1, use: c.use, base: c.base, model: c.model, first: c.first, firstModel: c.firstModel, keepKey: true }, "llm-used");
    const answer = await send(next);
    if (answer && !answer.ok) throw new Trouble(answer.text ?? "The simulator refused the choice.");
    // A provider whose key it did not have when it started is dropped by the simulator.
    if (answer && next.first && choice().first !== next.first) {
      await send(before);
      throw new Trouble(`The open simulator started without a key for ${next.first}: ${me("sim restart")}, then choose again. Nothing changed.`);
    }
    if (!answer) {
      writeJson(choiceFile, next);
      say(`The open simulator did not answer. The choice counts from its next start: ${me("sim restart")}`);
    }
  } else writeJson(choiceFile, next);
  const c = chosen();
  say(`The toy asks ${c.text}${up ? ", from its next turn on" : ""}.`);
  if (entry && !up && entry.engine !== "server") say(`${me("sim start")} starts the model too.`);
}

async function modelStatus(): Promise<void> {
  const s = running("model");
  const c = chosen();
  say(`Chosen:     ${c.text}`);
  if (s) {
    const there = await servers.served(`http://127.0.0.1:${s.port}`);
    say(`Running:    ${s.what} on http://127.0.0.1:${s.port} (process ${s.pid}, since ${new Date(s.at).toLocaleString()})${there ? "" : ", not answering yet"}`);
  }
  let others = false;
  for (const port of [8080, 8000, 11434]) {
    if (s?.port === port) continue;
    const there = await servers.served(`http://127.0.0.1:${port}`);
    if (!there) continue;
    others = true;
    say(`Also there: ${there.join(", ") || "a server without a model"} on http://127.0.0.1:${port}, not started by this command`);
  }
  if (!s && !others) say("Running:    no local model");
  if (c.entry?.engine === "server") say(`Server:     ${baseOf(c.entry)} ${(await servers.served(baseOf(c.entry))) ? "answers" : "does not answer"}`);
}

async function models(args: string[]): Promise<void> {
  const [what = "list", ...rest] = args;
  switch (what) {
    case "list":
      await list(parse(rest, ["--online"]).on.has("--online"));
      return;
    case "use": {
      const p = parse(rest, ["--online"]);
      let id = p.words[0] ?? "";
      if (!id) {
        const ids = await list(p.on.has("--online"));
        const typed = await question("\nNumber or name of the model (Enter: no change): ");
        if (!typed) return say("Nothing changed.");
        id = /^\d+$/.test(typed) ? (ids[Number(typed) - 1] ?? typed) : typed;
      }
      return use(id);
    }
    case "install": {
      const p = parse(rest, [], ["--gpu", "--dir"]);
      const id = p.words[0] ?? catalogue().find((m) => m.default)?.id ?? "";
      return /^https?:/.test(id) ? servers.installFile(id, gpu(p)) : servers.install(id, gpu(p), p.values.get("--dir") ?? "");
    }
    case "add": {
      const p = parse(rest, [], ["--model"]);
      const [id = "", address = ""] = p.words;
      if (!/^[a-z0-9][a-z0-9-]*$/.test(id) || !address) throw new Trouble(`Like this: ${me("models add mac http://192.168.1.20:8080")}`);
      const s = settings();
      if (id === "default" || online(id) || catalogue().some((m) => m.id === id)) throw new Trouble(`"${id}" is already the name of a model. Choose another name.`);
      const server = { id, base: cleanBase(address), model: p.values.get("--model") ?? "" };
      saveSettings({ ...s, servers: [...s.servers.filter((x) => x.id !== id), server] });
      const there = await servers.served(server.base);
      return say(there ? `Added. ${id} has: ${there.join(", ") || "no model loaded"}` : `Added, but ${server.base} does not answer now.`);
    }
    case "start": {
      const id = parse(rest, []).words[0];
      const entry = id ? local(id) : (chosen().entry ?? local(settings().backup ?? "gemma-3-4b"));
      return servers.start(entry);
    }
    case "stop": {
      const s = await stopProcess("model");
      return say(s ? `${s.what} is stopped.` : `No local model was started by this command. ${me("models status")} shows others.`);
    }
    case "restart": {
      const s = await stopProcess("model");
      return servers.start(s ? local(s.what) : (chosen().entry ?? local(settings().backup ?? "gemma-3-4b")));
    }
    case "status":
      return modelStatus();
    case "logs":
      return logs("model", rest);
    case "update":
      return servers.update(gpu(parse(rest, [], ["--gpu"])));
    case "remove": {
      const id = parse(rest, []).words[0];
      if (!id) throw new Trouble(`Which one? ${me("models list")}`);
      return servers.remove(id);
    }
    default:
      throw new Trouble(`There is no "models ${what}". See ${me("help models")}.`);
  }
}

// ------------------------------------------------------------------- simulators
async function simulator(args: string[]): Promise<void> {
  const [what = "status", ...rest] = args;
  switch (what) {
    case "build":
      return sim.build();
    case "start":
    case "restart": {
      const p = parse(rest, ["--foreground", "--no-local"], [], true);
      if (p.words.length) throw new Trouble(`"${p.words[0]}" is not an option. Options of toy-sim start with --.`);
      if (what === "restart") await sim.stop();
      return sim.start(p.rest, { foreground: p.on.has("--foreground"), noLocal: p.on.has("--no-local") });
    }
    case "stop":
      return say((await sim.stop()) ? "The simulator is closed." : "The simulator does not run.");
    case "status":
      return simStatus();
    case "logs":
      return logs("sim", rest);
    case "options":
      await run(sim.mustHave(), ["--help"]);
      return;
    default:
      throw new Trouble(`There is no "sim ${what}". See ${me("help sim")}.`);
  }
}

async function simStatus(): Promise<void> {
  const s = await sim.status();
  const exe = sim.program();
  say(`Desktop:    ${s.up ? `runs on http://127.0.0.1:${sim.PORT}/${s.ours ? ` (process ${s.ours.pid}, since ${new Date(s.ours.at).toLocaleString()})` : ", not started by this command"}` : s.ours ? "started, but its page does not answer" : "not running"}`);
  say(`Program:    ${exe || `not built (${me("sim build")})`}`);
}

async function browser(args: string[]): Promise<void> {
  const [what = "status", ...rest] = args;
  switch (what) {
    case "build":
      return web.build();
    case "start":
      return web.start();
    case "stop":
      return say((await stopProcess("web")) ? "The browser simulator is stopped." : "The browser simulator was not started by this command.");
    case "restart":
      await stopProcess("web");
      return web.start();
    case "status":
      return webStatus();
    case "logs":
      return logs("web", rest);
    default:
      throw new Trouble(`There is no "web ${what}". See ${me("help web")}.`);
  }
}

async function webStatus(): Promise<void> {
  const s = await web.status();
  say(`Browser:    ${s.up ? `runs on http://127.0.0.1:${web.PORT}/` : "not running on this computer"}`);
}

// ------------------------------------------------------------------- everything
const git = (...args: string[]): string => ask("git", args).out.trim();

async function status(): Promise<void> {
  await simStatus();
  await webStatus();
  say();
  await modelStatus();
  say();
  const branch = git("rev-parse", "--abbrev-ref", "HEAD");
  const news = Number(git("rev-list", "--count", "HEAD..origin/main") || 0);
  say(`Code:       ${branch} at ${git("log", "-1", "--format=%h %s")}${git("status", "--porcelain", "--untracked-files=no") ? ", with changes of your own" : ""}`);
  if (news) say(`            ${news} newer on main as of the last fetch (${me("update")})`);
  say(`Online:     ${me("deploy status")}`);
}

function doctor(): void {
  let missing = 0;
  const line = (ok: boolean, name: string, fix: string, optional = false): void => {
    if (!ok && !optional) missing++;
    say(`  ${cell(ok ? "ok" : optional ? "missing" : "MISSING", 9)}${cell(name, 34)}${ok ? "" : fix}`);
  };
  const how = (windows: string, mac: string, linux: string): string => (WINDOWS ? windows : MAC ? mac : linux);
  say("Needed:");
  line(true, `Node.js ${process.version}`, "");
  line(!!which("git"), "git", how("winget install Git.Git", "xcode-select --install", "sudo apt install git"));
  let builds = true;
  try {
    sim.cmake();
  } catch {
    builds = false;
  }
  line(builds, "cmake", how("winget install Kitware.CMake", "brew install cmake ninja", "sudo apt install cmake ninja-build"));
  line(sim.compiler(), "C++ compiler", how("Visual Studio 2022 or its Build Tools, with \"Desktop development with C++\"", "xcode-select --install", "sudo apt install build-essential"));
  say("For some commands:");
  line(!!which("git-lfs"), "Git LFS (trained voices)", how("winget install GitHub.GitLFS", "brew install git-lfs", "sudo apt install git-lfs"), true);
  line(!!which("gh"), "gh (deploy)", how("winget install GitHub.cli", "brew install gh", "https://cli.github.com"), true);
  line(!!(which("emcmake") || process.env.EMSDK), "Emscripten (web build)", "Optional: without it the build comes from GitHub", true);
  line(ask(WINDOWS ? "nvidia-smi.exe" : "nvidia-smi", ["-L"]).ok || (MAC && process.arch === "arm64"), "NVIDIA card or Apple silicon", "Local models run on the processor, slowly", true);
  say("Keys and secrets (only whether the files are there):");
  line(existsSync(join(ROOT, "cloud-secrets.local.env")), "cloud-secrets.local.env", "Online models and sending test runs; docs/simulators-and-models.md", true);
  line(!!sim.program(), "Built simulator", me("sim build"), true);
  if (missing) throw new Trouble(`\n${missing} needed program${missing === 1 ? " is" : "s are"} missing.`);
}

async function speech(check: boolean): Promise<void> {
  await tool("get-models", ["-NoLlm", ...(check ? ["-Check"] : [])], ["--no-llm", ...(check ? ["--check"] : [])]);
}

async function installAll(args: string[]): Promise<void> {
  const p = parse(args, ["--no-model", "--no-speech", "--no-build"], ["--gpu"]);
  doctor();
  if (!p.on.has("--no-build")) await sim.build();
  if (which("git-lfs")) {
    await must("git lfs install", "git", ["lfs", "install", "--local"]);
    await must("git lfs pull", "git", ["lfs", "pull"]);
  }
  if (!p.on.has("--no-speech")) await speech(false);
  if (!p.on.has("--no-model")) await servers.install("gemma-3-4b", gpu(p), "");
  say(`\nInstalled. ${me("start")} opens the simulator.`);
}

async function updateAll(args: string[]): Promise<void> {
  const p = parse(args, ["--models"]);
  if (git("status", "--porcelain", "--untracked-files=no")) throw new Trouble("There are changes of your own in the repository. Commit or stash them first (git status).");
  const branch = git("rev-parse", "--abbrev-ref", "HEAD");
  if (branch !== "main") say(`You are on the branch ${branch}, so that is what is updated. For the newest main: git switch main`);
  const before = git("rev-parse", "HEAD");
  await must("git pull", "git", ["pull", "--ff-only"]);
  const changed = before === git("rev-parse", "HEAD") ? [] : git("diff", "--name-only", before, "HEAD").split("\n");
  say(changed.length ? `${changed.length} files changed.` : "The code was already the newest.");
  const exe = sim.program();
  // toy-sim has the page inside, so the page's files count too.
  if (!exe || changed.some((f) => /^(toy|web\/public)\//.test(f))) await sim.build();
  if (web.built() && changed.some((f) => /^toy\//.test(f))) say(`The browser simulator here is older now: ${me("web build")}`);
  if (p.on.has("--models")) {
    await servers.update("");
    await speech(false);
  }
  say(`Up to date. The online simulator updates itself with every merge to main: ${me("deploy status")}`);
}

async function stopAll(): Promise<void> {
  say((await sim.stop()) ? "The simulator is closed." : "The simulator was not running.");
  if (await stopProcess("web")) say("The browser simulator is stopped.");
  const m = await stopProcess("model");
  if (m) say(`${m.what} is stopped.`);
}

async function perf(args: string[]): Promise<void> {
  const p = parse(args, [], ["--days"]);
  const dir = join(DATA, "perf");
  const files = existsSync(dir) ? readdirSync(dir).filter((f) => f.endsWith(".jsonl")).map((f) => join(dir, f)) : [];
  if (!files.length) throw new Trouble("There is no performance log yet; the simulator writes it while it runs.");
  await run(process.execPath, [join(ROOT, "web", "perf-report.mjs"), "--days", String(count(p, "--days", 7, 90)), ...files]);
}

const COMMANDS: Record<string, (args: string[]) => void | Promise<void>> = {
  install: installAll,
  update: updateAll,
  start: (a) => simulator(["start", ...a]),
  stop: stopAll,
  restart: async (a) => {
    await stopAll();
    await simulator(["start", ...a]);
  },
  status,
  doctor,
  models,
  model: models,
  sim: simulator,
  web: browser,
  speech: (a) => speech(a[0] === "status"),
  test,
  deploy,
  perf,
};

export async function main(args: string[]): Promise<number> {
  const [name = "help", ...rest] = args;
  try {
    if (["help", "--help", "-h"].includes(name)) say(help(rest[0] ?? ""));
    else if (rest.includes("--help") && !rest.includes("--")) say(help(name));
    else {
      const command = Object.hasOwn(COMMANDS, name) ? COMMANDS[name] : undefined;
      if (!command) throw new Trouble(`There is no command "${name}". See ${me("help")}.`);
      await command(rest);
    }
    return 0;
  } catch (e) {
    if (!(e instanceof Trouble)) throw e;
    console.error(e.message);
    return 1;
  }
}
