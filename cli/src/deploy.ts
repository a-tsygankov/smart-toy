// The hosted simulator on Cloudflare. GitHub builds and deploys it (web.yml):
// on every merge to main that touches toy/, web/ or sim-ui/, or when asked.
import { join } from "node:path";
import { me, must, parse, question, REPO, ROOT, say, sleep, Trouble, WINDOWS } from "./base.ts";
import { api } from "./github.ts";
import { answers } from "./processes.ts";

interface Run { id: number; status: string; conclusion: string | null; head_sha: string; event: string; created_at: string; html_url: string }
const RUNS = `repos/${REPO}/actions/workflows/web.yml/runs?branch=main&per_page=1`;
const latest = (): Run | undefined => api<{ workflow_runs: Run[] }>(RUNS).workflow_runs[0];

interface Live { sha: string; state: string; url: string; at: string }
/** The newest version that was deployed with success. */
function live(): Live | null {
  for (const d of api<{ id: number; sha: string; created_at: string }[]>(`repos/${REPO}/deployments?environment=sim&per_page=10`)) {
    const s = api<{ state: string; environment_url: string }[]>(`repos/${REPO}/deployments/${d.id}/statuses?per_page=10`).find((x) => x.state === "success");
    if (s) return { sha: d.sha, state: s.state, url: s.environment_url, at: d.created_at };
  }
  return null;
}

/** Commits on main after sha, and whether any of them changes what is deployed. */
function behind(sha: string): { commits: string[]; matters: boolean } {
  const c = api<{ commits: { sha: string; commit: { message: string } }[]; files?: { filename: string }[] }>(`repos/${REPO}/compare/${sha}...main`);
  return {
    commits: c.commits.map((x) => `${x.sha.slice(0, 7)} ${x.commit.message.split("\n")[0] ?? ""}`),
    matters: (c.files ?? []).some((f) => /^(toy|web|sim-ui)\//.test(f.filename) || f.filename === ".github/workflows/web.yml"),
  };
}

const local = (iso: string): string => new Date(iso).toLocaleString();

function report(): { now: Live | null; news: ReturnType<typeof behind> | null } {
  const now = live();
  if (!now) {
    say("Nothing is deployed yet.");
    return { now, news: null };
  }
  say(`Online:  ${now.sha.slice(0, 7)}, deployed ${local(now.at)}`);
  const news = behind(now.sha);
  if (!news.commits.length) say("Main:    the same version");
  else {
    say(`Main:    ${news.commits.length} newer, ${news.matters ? "with changes for the simulator" : "nothing that changes the simulator"}`);
    for (const c of news.commits.slice(-8)) say(`         ${c}`);
  }
  return { now, news };
}

async function status(): Promise<void> {
  const { now } = report();
  const r = latest();
  if (r) say(`Last run: ${r.status === "completed" ? r.conclusion : r.status}, ${local(r.created_at)}  ${r.html_url}`);
  if (!now) return;
  const page = await answers(new URL("/login", now.url).href, 8000);
  say(`Address: ${now.url} (${page.status === 200 ? "answers" : page.status ? `answers with status ${page.status}` : "does not answer from here"})`);
}

async function watch(id: number): Promise<void> {
  let told = "";
  for (;;) {
    const r = api<Run>(`repos/${REPO}/actions/runs/${id}`);
    const jobs = api<{ jobs: { name: string; status: string; conclusion: string | null }[] }>(`repos/${REPO}/actions/runs/${id}/jobs`).jobs;
    const now = jobs.map((j) => `${j.name}: ${j.conclusion ?? j.status}`).join(", ") || r.status;
    if (now !== told) say(`  ${(told = now)}`);
    if (r.status === "completed") {
      if (r.conclusion !== "success") throw new Trouble(`The deployment ended with ${r.conclusion}: ${r.html_url}`);
      return;
    }
    await sleep(10_000);
  }
}

async function start(args: string[]): Promise<void> {
  const p = parse(args, ["--yes"]);
  const before = latest();
  if (before && before.status !== "completed") {
    say(`A deployment is already on its way: ${before.html_url}`);
    await watch(before.id);
    return status();
  }
  report();
  if (!p.on.has("--yes") && !/^(y|yes|д|да)$/i.test(await question("Deploy main to the online simulator now? [y/N] "))) {
    throw new Trouble("Nothing was deployed. Answer y, or add --yes.");
  }
  api(`repos/${REPO}/actions/workflows/web.yml/dispatches`, ["-X", "POST", "-f", "ref=main"]);
  let r: Run | undefined;
  for (let i = 0; i < 30; i++) {
    await sleep(2000);
    r = latest();
    if (r && r.id !== before?.id) break;
  }
  if (!r || r.id === before?.id) throw new Trouble(`GitHub did not start it. See https://github.com/${REPO}/actions`);
  say(`Started: ${r.html_url}`);
  await watch(r.id);
  await status();
}

export async function deploy(args: string[]): Promise<void> {
  const [what = "status", ...rest] = args;
  if (what === "status") return status();
  if (what === "start") return start(rest);
  if (what === "watch") {
    const r = latest();
    if (!r) throw new Trouble("There was no deployment yet.");
    say(r.html_url);
    return watch(r.id);
  }
  if (what === "setup") {
    if (!WINDOWS) throw new Trouble("The setup script is for Windows (web/README.md, Deploy).");
    return must("The setup", "powershell.exe", ["-NoProfile", "-ExecutionPolicy", "Bypass", "-File", join(ROOT, "web", "setup-cloudflare.ps1"), ...rest]);
  }
  throw new Trouble(`deploy takes status, start, watch or setup. See ${me("help deploy")}.`);
}
