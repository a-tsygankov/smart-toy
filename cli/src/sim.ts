// The desktop simulator: building toy-sim, starting it, talking to it, ending it.
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { availableParallelism } from "node:os";
import { join } from "node:path";
import { ask, background, DATA, lastLines, me, must, ROOT, run, say, sleep, Trouble, which, WINDOWS } from "./base.ts";
import { choice, chosen, local, settings } from "./models.ts";
import { download, installed, start as startModel } from "./servers.ts";
import { answers, ended, forget, logOf, markOf, remember, running, stop as kill } from "./processes.ts";

export const PORT = 8770;
const BUILD = join(ROOT, "build", "toy");
const PROGRAM = WINDOWS ? "toy-sim.exe" : "toy-sim";

/** build/toy, which this command builds; else the newest other one, as run-sim does. */
export function program(): string {
  const places = (d: string): string[] => [join(d, PROGRAM), join(d, "Release", PROGRAM)];
  const own = places(BUILD).find(existsSync);
  if (own) return own;
  const builds = join(ROOT, "build");
  if (!existsSync(builds)) return "";
  const all = readdirSync(builds).flatMap((d) => places(join(builds, d))).filter(existsSync);
  return all.sort((a, b) => statSync(b).mtimeMs - statSync(a).mtimeMs)[0] ?? "";
}
export function mustHave(): string {
  const p = program();
  if (!p) throw new Trouble(`The simulator is not built yet: ${me("sim build")}`);
  return p;
}

// ------------------------------------------------------------------- build
const cached = (name: string): string => {
  const file = join(BUILD, "CMakeCache.txt");
  if (!existsSync(file)) return "";
  return new RegExp(`^${name}:[^=]*=(.*)$`, "m").exec(readFileSync(file, "utf8"))?.[1]?.trim() ?? "";
};

/** Visual Studio with a C++ compiler, newest first: its generator name and its own cmake. */
function visualStudio(): { generator: string; cmake: string } | null {
  const vswhere = join(process.env["ProgramFiles(x86)"] ?? "C:\\Program Files (x86)", "Microsoft Visual Studio", "Installer", "vswhere.exe");
  if (!existsSync(vswhere)) return null;
  const r = ask(vswhere, ["-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-format", "json", "-utf8"]);
  let found: { installationPath?: string; installationVersion?: string; catalog?: { productLineVersion?: string } }[] = [];
  try {
    found = JSON.parse(r.out) as typeof found;
  } catch {
    return null;
  }
  const vs = found[0];
  const major = vs?.installationVersion?.split(".")[0];
  const year = vs?.catalog?.productLineVersion ?? { 16: "2019", 17: "2022" }[Number(major)];
  if (!vs?.installationPath || !major || !year) return null;
  const cmake = join(vs.installationPath, "Common7", "IDE", "CommonExtensions", "Microsoft", "CMake", "CMake", "bin", "cmake.exe");
  return { generator: `Visual Studio ${major} ${year}`, cmake: existsSync(cmake) ? cmake : "" };
}

const SDL = "SDL2-2.30.10";
const SDL_URL = `https://github.com/libsdl-org/SDL/releases/download/release-2.30.10/${SDL}.tar.gz`;  // as in toy/CMakeLists.txt
const SDL_SHA = "f59adf36a0fcf4c94198e7d3d776c1b3824211ab7aeebeb31fe19836661196aa";

/** Some cmake programs on Windows cannot check HTTPS certificates, so SDL2 is fetched here. */
async function sdl(): Promise<string> {
  const deps = join(ROOT, "build", "deps");
  const dir = join(deps, SDL);
  if (!existsSync(join(dir, "CMakeLists.txt"))) {
    const archive = join(deps, `${SDL}.tar.gz`);
    say("Downloading SDL2");
    await download(SDL_URL, archive, { sha256: SDL_SHA });
    await must("Unpacking SDL2", "tar.exe", ["-xzf", archive, "-C", deps]);
  }
  return dir;
}

export function cmake(): string {
  const before = cached("CMAKE_COMMAND");
  const found = (before && existsSync(before) ? before : "") || which("cmake") || (WINDOWS ? (visualStudio()?.cmake ?? "") : "");
  if (!found) throw new Trouble(`cmake was not found. ${me("doctor")} says how to install it.`);
  return found;
}

export const compiler = (): boolean => (WINDOWS ? visualStudio() !== null : ["c++", "g++", "clang++"].some((c) => which(c) !== ""));

/** On Windows a running toy-sim.exe cannot be replaced. */
function inTheWay(): boolean {
  return WINDOWS && /toy-sim\.exe/i.test(ask("tasklist.exe", ["/FI", "IMAGENAME eq toy-sim.exe", "/FO", "CSV", "/NH"]).out);
}

export async function build(): Promise<void> {
  const again = (await status()).up;
  if (again) {
    say("Closing the simulator to rebuild it.");
    await stop();
  }
  if (inTheWay()) throw new Trouble("A simulator is still open, and Windows cannot replace a running program. Close it and try again.");
  const c = cmake();
  if (!cached("CMAKE_HOME_DIRECTORY")) {
    const args = ["-S", join(ROOT, "toy"), "-B", BUILD];
    if (WINDOWS) {
      const vs = visualStudio();
      if (!vs) throw new Trouble(`No Visual Studio with C++ was found. ${me("doctor")} says how to install it.`);
      args.push("-G", vs.generator, "-A", "x64", `-DFETCHCONTENT_SOURCE_DIR_SDL2=${(await sdl()).replaceAll("\\", "/")}`);
    } else {
      args.push("-DCMAKE_BUILD_TYPE=Release", ...(which("ninja") ? ["-G", "Ninja"] : []));
    }
    await must("Preparing the build", c, args);
  }
  await must("The build", c, ["--build", BUILD, "--config", "Release", "--parallel", String(availableParallelism())]);
  say(`Built ${program()}`);
  if (again) await start([]);
}

// ------------------------------------------------------------------- run
const url = `http://127.0.0.1:${PORT}/`;

export async function status(): Promise<{ up: boolean; ours: ReturnType<typeof running> }> {
  const r = await answers(url);
  return { up: r.status === 200 && r.body.includes("/desktop.js"), ours: running("sim") };
}

/** The model the toy will ask, or its backup, runs before the simulator looks for it. */
async function prepareModel(): Promise<void> {
  const c = chosen();
  if (c.entry) {
    if (c.entry.engine === "server") return;
    return startModel(c.entry);
  }
  if (choice().use === "own" || running("model")) return;
  const backup = local(settings().backup ?? "gemma-3-4b");
  if (!installed(backup)) return;
  try {
    await startModel(backup);
  } catch (e) {
    if (!(e instanceof Trouble)) throw e;
    say(`The toy goes without its local backup. ${e.message}`);
  }
}

export async function start(options: string[], how: { foreground?: boolean; noLocal?: boolean } = {}): Promise<void> {
  const exe = mustHave();
  if ((await status()).up) return say(`The simulator already runs: ${url}`);
  if (!how.noLocal) await prepareModel();
  say(`The toy asks ${chosen().text}.`);
  // As in run-sim.sh: elsewhere than on Windows the voice also plays here when a board is linked.
  const args = ["--llm", "auto", ...(!WINDOWS ? ["--laptop-speaker"] : []), ...(process.env.SMART_TOY_DATA ? ["--storage", DATA] : []), ...options];
  if (how.foreground) {
    const code = await run(exe, args);
    if (code) throw new Trouble(`The simulator ended with code ${code}.`);
    return;
  }
  const log = logOf("sim");
  const pid = await background(exe, args, log);
  remember("sim", { pid, port: PORT, what: exe });
  for (const until = Date.now() + 40_000; !(await status()).up; await sleep(300)) {
    if (!markOf(pid)) {
      forget("sim");
      const text = lastLines(log, 15);
      // --list-voices, --show-memory and the like print and end.
      if (options.length && !/error|unknown|try --help/i.test(text)) return say(text);
      throw new Trouble(`The simulator stopped while starting:\n${text}`);
    }
    if (Date.now() > until) {
      if (options.some((o) => /^--(classic-window|ui-port)/.test(o))) break;
      throw new Trouble(`The simulator started but its page does not answer at ${url}. See ${me("sim logs")}.`);
    }
  }
  say(`The simulator runs: ${url} (process ${pid}). Log: ${log}`);
}

interface Answer {
  t?: string;
  request?: number;
  ok?: boolean;
  text?: string;
}
// Node's WebSocket takes headers, which its types do not say. The simulator
// lets in only its own page's address (sim_ui_server.hpp).
const Socket = WebSocket as unknown as new (address: string, options: { headers: Record<string, string> }) => WebSocket;

/** Sends one message to the running simulator. With wanted, waits for that answer. */
export function tell(message: Record<string, unknown>, wanted = "", ms = 5000): Promise<Answer | null> {
  return new Promise((done) => {
    const socket = new Socket(`ws://127.0.0.1:${PORT}/ws?tool`, { headers: { origin: `http://127.0.0.1:${PORT}` } });
    const finish = (a: Answer | null): void => {
      clearTimeout(timer);
      socket.close();
      done(a);
    };
    const timer = setTimeout(() => finish(null), ms);
    socket.onerror = () => finish(null);
    socket.onclose = () => finish(wanted ? null : {});
    socket.onopen = () => socket.send(JSON.stringify(message));
    socket.onmessage = (e) => {
      if (!wanted || typeof e.data !== "string") return;
      const a = JSON.parse(e.data) as Answer;
      if (a.t === wanted && (message.request === undefined || a.request === message.request)) finish(a);
    };
  });
}

/** Asks it to close, so that memory and marks are saved; ends it only if it does not. */
export async function stop(): Promise<boolean> {
  const { up, ours } = await status();
  if (!up && !ours) return false;
  if (up) await tell({ t: "quit" }, "", 15_000);
  if (ours && !(await ended(ours.pid, up ? 12_000 : 0))) {
    say("It did not close by itself (an older build does not know how), so it is ended.");
    await kill("sim");
  }
  forget("sim");
  for (const until = Date.now() + 5000; (await status()).up; await sleep(300)) {
    if (Date.now() > until) throw new Trouble("The simulator was not started by this command and does not close when asked. Close its window.");
  }
  return true;
}
