// The hosted simulator, run on this computer: Worker, page and a local database.
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { background, lastLines, MAC, me, must, npm, REPO, ROOT, say, sleep, Trouble, which, WINDOWS } from "./base.ts";
import { api } from "./github.ts";
import { answers, logOf, markOf, remember, running } from "./processes.ts";

export const PORT = 8787;
const url = `http://127.0.0.1:${PORT}/`;
const WEB = join(ROOT, "web");
const PUBLIC = join(WEB, "public");
const PARTS = ["toy-web.js", "toy-web.wasm"];
const WRANGLER = join(WEB, "node_modules", "wrangler", "bin", "wrangler.js");

export const built = (): boolean => PARTS.every((f) => existsSync(join(PUBLIC, f)));

/** The toy as WebAssembly: compiled here with Emscripten, else the newest one GitHub built from main. */
export async function build(): Promise<void> {
  const sdk = process.env.EMSDK ? join(process.env.EMSDK, "upstream", "emscripten") : "";
  const emcmake = which("emcmake") || (sdk && existsSync(join(sdk, WINDOWS ? "emcmake.bat" : "emcmake")) ? join(sdk, WINDOWS ? "emcmake.bat" : "emcmake") : "");
  if (emcmake) {
    const dir = join(ROOT, "build", "web");
    const args = ["cmake", "-S", join(ROOT, "toy"), "-B", dir, "-DCMAKE_BUILD_TYPE=Release"];
    if (WINDOWS) await must("Preparing the build", "cmd.exe", ["/d", "/s", "/c", emcmake, ...args]);
    else await must("Preparing the build", emcmake, args);
    await must("The build", "cmake", ["--build", dir, "--parallel"]);
    for (const f of PARTS) copyFileSync(join(dir, f), join(PUBLIC, f));
    return say("Built the toy for the browser.");
  }
  say("Emscripten is not installed, so the newest build of main comes from GitHub.");
  interface Artifact { id: number; expired: boolean; created_at: string; workflow_run: { head_branch: string; head_sha: string } }
  const list = api<{ artifacts: Artifact[] }>(`repos/${REPO}/actions/artifacts?name=web-public&per_page=100`).artifacts;
  const newest = list.find((a) => !a.expired && a.workflow_run.head_branch === "main");
  if (!newest) throw new Trouble("GitHub has no recent build of main. Install Emscripten (web/README.md) or start a deployment first.");
  const tmp = mkdtempSync(join(tmpdir(), "smart-toy-"));
  try {
    const zip = join(tmp, "web.zip");
    const r = spawnSync("gh", ["api", `repos/${REPO}/actions/artifacts/${newest.id}/zip`], { maxBuffer: 1 << 30, windowsHide: true });
    if (r.status !== 0) throw new Trouble("Downloading the build from GitHub failed.");
    writeFileSync(zip, r.stdout);
    // tar opens zip files on Windows and macOS, not on Linux.
    if (WINDOWS || MAC) await must("Unpacking", "tar", ["-xf", zip, "-C", tmp, ...PARTS]);
    else await must("Unpacking", "unzip", ["-q", zip, ...PARTS, "-d", tmp]);
    for (const f of PARTS) copyFileSync(join(tmp, f), join(PUBLIC, f));
    say(`Took the build of ${newest.workflow_run.head_sha.slice(0, 7)} (${newest.created_at.slice(0, 10)}).`);
  } finally {
    rmSync(tmp, { recursive: true, force: true });
  }
}

export async function modules(): Promise<void> {
  const lock = join(WEB, "package-lock.json");
  const done = join(WEB, "node_modules", ".package-lock.json");
  if (!existsSync(done) || statSync(lock).mtimeMs > statSync(done).mtimeMs) await npm(["ci", "--no-audit", "--no-fund"], WEB);
}

export async function status(): Promise<{ up: boolean; ours: ReturnType<typeof running> }> {
  const r = await answers(`${url}login`);
  return { up: r.status === 200, ours: running("web") };
}

export async function start(): Promise<void> {
  if ((await status()).up) return say(`The browser simulator already runs: ${url}`);
  if (!built()) await build();
  await modules();
  const vars = join(WEB, ".dev.vars");
  const fresh = !existsSync(vars);
  if (fresh) writeFileSync(vars, "SIM_PASSCODE=dev\n");
  // Workers AI needs a Cloudflare sign-in, so the local copy goes without.
  const config = readFileSync(join(WEB, "wrangler.jsonc"), "utf8").split("\n").filter((l) => !l.includes('"ai": {')).join("\n");
  writeFileSync(join(WEB, "wrangler.local.jsonc"), config);
  mkdirSync(join(WEB, ".wrangler"), { recursive: true });
  const wrangler = (args: string[]): string[] => [WRANGLER, ...args, "-c", "wrangler.local.jsonc"];
  const quiet = { cwd: WEB, env: { CI: "1", WRANGLER_SEND_METRICS: "false" } };
  await must("Preparing the local database", process.execPath, wrangler(["d1", "migrations", "apply", "smart-toy-sim", "--local"]), quiet);
  const log = logOf("web");
  const pid = await background(process.execPath, wrangler(["dev", "--port", String(PORT), "--ip", "127.0.0.1"]), log, quiet);
  remember("web", { pid, port: PORT, what: "wrangler dev" });
  for (const until = Date.now() + 60_000; !(await status()).up; await sleep(500)) {
    if (!markOf(pid)) throw new Trouble(`The browser simulator stopped while starting:\n${lastLines(log, 15)}`);
    if (Date.now() > until) throw new Trouble(`It does not answer at ${url}. See ${me("web logs")}.`);
  }
  say(`The browser simulator runs: ${url}`);
  say(fresh ? "Sign in with any name and the passcode dev." : "Sign in with any name and the passcode in web/.dev.vars.");
  say("It has no online models here; choose your own server in its settings.");
}
