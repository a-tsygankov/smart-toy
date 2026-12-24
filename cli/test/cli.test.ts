// The parts that need no simulator and no model: choices, sets, options and
// processes. test/smoke.mjs tries the real programs.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer, type Server } from "node:http";
import type { AddressInfo } from "node:net";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { after, test } from "node:test";

const data = mkdtempSync(join(tmpdir(), "smart-toy-test-"));
process.env.SMART_TOY_DATA = data;
after(() => rmSync(data, { recursive: true, force: true }));

const { background, parse, readJson, Trouble } = await import("../src/base.ts");
const models = await import("../src/models.ts");
const processes = await import("../src/processes.ts");
const servers = await import("../src/servers.ts");
const tests = await import("../src/tests.ts");
const { help } = await import("../src/help.ts");
const { main } = await import("../src/main.ts");

const listen = (server: Server): Promise<string> =>
  new Promise((done) => server.listen(0, "127.0.0.1", () => done(`http://127.0.0.1:${(server.address() as AddressInfo).port}`)));

test("options: known ones, values, and the rest for toy-sim", () => {
  const p = parse(["--no-local", "--voice", "piper-denis", "--forget"], ["--no-local", "--foreground"], [], true);
  assert.deepEqual([...p.on], ["--no-local"]);
  assert.deepEqual(p.rest, ["--voice", "piper-denis", "--forget"]);
  assert.equal(parse(["--model=a,b", "x"], [], ["--model"]).values.get("--model"), "a,b");
  assert.throws(() => parse(["--nope"], []), Trouble);
  assert.throws(() => parse(["--model", "--patient"], ["--patient"], ["--model"]), /needs a value/);
});

test("choosing keeps what the simulator's page needs, and never moves a key", () => {
  const none = models.choice();
  assert.equal(none.use, "online");
  const page = { ...none, use: "own" as const, base: "http://box:1", model: "m", key: "secret" };
  const gemini = models.choose("gemini/gemini-2.5-flash", page);
  assert.deepEqual([gemini.use, gemini.first, gemini.firstModel, gemini.key], ["online", "gemini", "gemini-2.5-flash", "secret"]);
  const gemma = models.choose("gemma-3-4b", page);
  assert.deepEqual([gemma.use, gemma.base, gemma.model, gemma.key], ["own", "http://127.0.0.1:8080", "smart-toy", ""]);
  assert.equal(models.chosen(gemma).id, "gemma-3-4b");
  assert.equal(models.chosen(gemini).id, "gemini/gemini-2.5-flash");
  assert.equal(models.chosen(models.choose("default", page)).id, "default");
  assert.equal(models.chosen(page).id, "");  // a server typed in the page has no name here
  assert.equal(models.chosen(models.choose("ollama/qwen3:4b", none)).id, "ollama/qwen3:4b");
  assert.equal(models.chosen(models.choose("neutrino-2", none)).entry?.engine, "fermion");
  assert.throws(() => models.choose("nothing-like-it", none), /models list/);
});

test("addresses", () => {
  assert.equal(models.cleanBase("http://192.168.1.20:8080/v1/"), "http://192.168.1.20:8080");
  for (const bad of ["box:1", "ftp://box", "http://me:pw@box", "http://box/?a=1", "nothing"]) assert.throws(() => models.cleanBase(bad), Trouble);
});

test("the catalogue has all a download needs", () => {
  const list = models.catalogue();
  assert.equal(list.filter((m) => m.default).length, 1);
  assert.equal(new Set(list.map((m) => m.alias)).size, list.length);
  for (const m of list.filter((x) => x.engine === "llamacpp")) {
    assert.match(m.sha256 ?? "", /^[0-9a-f]{64}$/, m.id);
    assert.ok(m.url?.endsWith(`/${m.file}`), m.id);
    // chooseModel in llm.cpp passes these over.
    assert.doesNotMatch(m.alias, /guard|tts|embed|vision|image|audio|coder|math|-r1/, m.id);
  }
});

test("sets name conversations that exist, in their usual order and once", () => {
  const { scenarios, sets } = tests.conversations();
  const ids = scenarios.map((s) => s.id);
  assert.ok(ids.length > 10);
  assert.equal(new Set(sets.map((s) => s.id)).size, sets.length);
  for (const s of sets) {
    assert.ok(s.scenarios.length, s.id);
    for (const id of s.scenarios) assert.ok(ids.includes(id), `${s.id}: ${id}`);
  }
  assert.deepEqual(tests.pick(["all"]), ids);
  const some = tests.pick(["safety", "quick,hurt-ru"]);
  assert.deepEqual(some, ids.filter((id) => some.includes(id)));
  assert.equal(new Set(some).size, some.length);
  assert.throws(() => tests.pick(["nope"]), /test list/);
});

test("online models share a run; each local one gets its own", () => {
  const b = tests.batches(["script", "gemma-3-4b", "gemini", "ollama/qwen3:4b", "gemini"]);
  assert.deepEqual(b.map((x) => x.llm), [["script", "gemini"], ["llamacpp/smart-toy"], ["ollama/qwen3:4b"]]);
  assert.deepEqual(b[1]?.options, ["--llm-local", "http://127.0.0.1:8080"]);
  assert.equal(b[0]?.entry, null);
});

test("results are added up by model, the best first", () => {
  const rows = tests.table([
    { id: "1", at: "", llm: { id: "script" }, passed: 3, checks: 6, asked: 0, answered: 0, medianMs: -1 },
    { id: "2", at: "", llm: { id: "gemini/x" }, passed: 5, checks: 6, asked: 4, answered: 4, medianMs: 700 },
    { id: "3", at: "", llm: { id: "gemini/x" }, passed: 6, checks: 6, asked: 4, answered: 3, medianMs: 900 },
  ]);
  assert.deepEqual(rows.map((r) => [r.model, r.runs, r.passed, r.checks, r.answered]), [["gemini/x", 2, 11, 12, 7], ["script", 1, 3, 6, 0]]);
  assert.equal(rows[1]?.ms, 0);
});

test("the real graphics card is used alone beside an integrated one", () => {
  const two = "Available devices:\n  Vulkan0: Intel(R) Iris(R) Xe Graphics (16000 MiB, 15000 MiB free)\n  Vulkan1: NVIDIA RTX 2000 Ada (8188 MiB, 7000 MiB free)\n";
  assert.equal(servers.discreteDevice(two), "Vulkan1");
  assert.equal(servers.discreteDevice("  CUDA0: NVIDIA RTX 2000 Ada (8188 MiB, 7000 MiB free)\n"), "");
});

test("Neutrino-2's program is found in its environment or in a folder around it", () => {
  const win = process.platform === "win32";
  const dir = join(data, "neutrino-2");
  const bin = join(dir, "env", win ? "Scripts" : "bin");
  mkdirSync(bin, { recursive: true });
  assert.equal(servers.fermion(dir), "");
  const program = join(bin, win ? "fermion.exe" : "fermion");
  writeFileSync(program, "");
  assert.equal(servers.fermion(dir), program);
  assert.equal(servers.fermion(join(dir, "env")), program);
  assert.match(models.catalogue().find((m) => m.engine === "fermion")?.version ?? "", /^\d+\.\d+\.\d+$/);
});

test("a started program is known until it ends, and stopped with its children", async () => {
  const child = join(data, "child.txt");
  const script = `
    const { spawn } = require("node:child_process");
    const c = spawn(process.execPath, ["-e", "setInterval(() => {}, 1000)"], { stdio: "ignore" });
    require("node:fs").writeFileSync(${JSON.stringify(child)}, String(c.pid));
    console.log("up");
    setInterval(() => {}, 1000);`;
  const pid = await background(process.execPath, ["-e", script], processes.logOf("web"));
  processes.remember("web", { pid, port: 1, what: "x" });
  for (let i = 0; i < 100 && !existsSync(child); i++) await new Promise((r) => setTimeout(r, 100));
  assert.equal(processes.running("web")?.pid, pid);
  assert.equal((await processes.stop("web"))?.pid, pid);
  assert.equal(processes.markOf(pid), "");
  assert.ok(await processes.ended(Number(readFileSync(child, "utf8")), 5000), "its child still runs");
  assert.equal(processes.running("web"), null);
  assert.equal(await processes.stop("web"), null);
});

test("a number that now belongs to another program is not stopped", async () => {
  processes.remember("web", { pid: process.pid, port: 1, what: "x" });
  const file = join(data, "cli", "web.json");
  const s = readJson<{ mark: string }>(file, { mark: "" });
  assert.ok(s.mark);
  writeFileSync(file, JSON.stringify({ ...s, mark: process.platform === "win32" ? "other.exe" : "Mon Jan  1 00:00:00 2024" }));
  assert.equal(await processes.stop("web"), null);
});

test("a download goes on where it stopped and is checked", async () => {
  const body = Buffer.from("0123456789".repeat(1000));
  const ranges: string[] = [];
  let refuse = 1;
  const server = createServer((q, r) => {
    const from = Number(/bytes=(\d+)-/.exec(q.headers.range ?? "")?.[1] ?? 0);
    ranges.push(q.headers.range ?? "");
    // Hugging Face does this to GitHub's machines now and then.
    if (refuse-- > 0) return void r.writeHead(403).end();
    r.writeHead(from ? 206 : 200, { "content-length": body.length - from });
    r.end(body.subarray(from));
  });
  const base = await listen(server);
  try {
    const to = join(data, "dl", "m.gguf");
    mkdirSync(join(data, "dl"), { recursive: true });
    writeFileSync(`${to}.part`, body.subarray(0, 4000));
    const sha256 = createHash("sha256").update(body).digest("hex");
    await servers.download(`${base}/m`, to, { bytes: body.length, sha256 });
    assert.deepEqual(ranges, ["bytes=4000-", "bytes=4000-"]);
    assert.ok(readFileSync(to).equals(body));
    await assert.rejects(servers.download(`${base}/m`, join(data, "dl", "bad"), { bytes: body.length, sha256: "0".repeat(64) }), /checksum/);
    assert.ok(!existsSync(join(data, "dl", "bad")) && !existsSync(join(data, "dl", "bad.part")));
  } finally {
    server.close();
  }
});

test("a server on the network is added, chosen and taken off", async () => {
  const server = createServer((_q, r) => r.end('{"data":[{"id":"big-model"}]}'));
  const base = await listen(server);
  try {
    assert.equal(await main(["models", "add", "box", `${base}/v1`, "--model", "big-model"]), 0);
    assert.deepEqual(await servers.served(base), ["big-model"]);
    models.settings().servers.forEach((s) => assert.equal(s.base, base));
    writeFileSync(models.choiceFile, JSON.stringify(models.choose("box", models.choice())));
    assert.equal(models.chosen().id, "box");
    assert.equal(await main(["models", "remove", "box"]), 0);
    assert.equal(models.chosen().id, "");
    assert.equal(await main(["models", "add", "gemini", base]), 1);
  } finally {
    server.close();
    server.closeAllConnections();
  }
});

test("help for everything, and a plain word for what does not exist", async () => {
  for (const t of ["", "models", "sim", "web", "test", "deploy"]) assert.ok(help(t).length > 200, t);
  assert.equal(await main(["help"]), 0);
  assert.equal(await main(["toString"]), 1);
  assert.equal(await main(["models", "nope"]), 1);
});
