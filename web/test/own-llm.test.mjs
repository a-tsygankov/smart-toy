import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { NOT_CHAT, addressSpace, loadChoice, shownChoice, withSavedKey, parseAddress, readModels, request, saveChoice, testServer } from "../public/own-llm.js";

const store = (value) => ({ value, getItem() { return this.value ?? null; }, setItem(_, v) { this.value = v; } });
const own = { use: "own", base: "http://192.168.1.20:11434", model: "", key: "" };
const answer = (status, body) => async () => new Response(typeof body === "string" ? body : JSON.stringify(body), { status });
const list = answer(200, { data: [{ id: "gemma3:4b" }, { id: "qwen3" }] });
const down = async () => { throw new TypeError("Failed to fetch"); };

test("an address is understood however it was pasted", () => {
  for (const s of ["192.168.1.20:11434", " http://192.168.1.20:11434/ ", "http://192.168.1.20:11434/v1", "http://192.168.1.20:11434/v1/chat/completions", "192.168.1.20:11434/v1/models"])
    assert.equal(parseAddress(s).base, own.base, s);
  assert.equal(parseAddress("https://ai.home.example/llm/v1/").base, "https://ai.home.example/llm");
  assert.equal(parseAddress("localhost:1234").base, "http://localhost:1234");
  for (const s of ["", "  ", undefined, "http://", "ftp://box", "http://me:secret@box:1"]) assert.ok(parseAddress(s).error, String(s));
});

test("the browser is told where a plain http server is", () => {
  assert.equal(addressSpace("http://192.168.1.20:11434"), "local");
  assert.equal(addressSpace("http://box.local:1"), "local");
  for (const h of ["localhost", "127.0.0.1", "[::1]"]) assert.equal(addressSpace(`http://${h}:1234`), "loopback", h);
  assert.equal(addressSpace("https://192.168.1.20"), undefined);
});

test("the choice is kept, and a broken one means the online models", () => {
  const s = store();
  assert.equal(loadChoice(s).use, "online");
  saveChoice(s, { ...own, model: "qwen3", key: "k" });
  assert.deepEqual(loadChoice(s), { ...own, model: "qwen3", key: "k" });
  for (const bad of ["{", "null", "5", '{"use":"own"}', '{"use":"own","base":7,"model":{}}']) {
    const c = loadChoice(store(bad));
    assert.equal(typeof c.model, "string", bad);
    if (bad !== '{"use":"own","base":7,"model":{}}') assert.equal(c.use, "online", bad);
  }
  assert.equal(loadChoice({ getItem() { throw new Error("blocked"); } }).use, "online");
});

test("a call carries the key and follows no redirect", async () => {
  let seen;
  const r = await request({ ...own, key: "k" }, { method: "POST", path: "/v1/chat/completions", body: "{}", timeoutMs: 1000 },
    async (url, init) => { seen = { url, ...init }; return new Response("hi", { status: 429 }); });
  assert.deepEqual(r, { status: 429, text: "" });
  assert.equal(seen.url, own.base + "/v1/chat/completions");
  assert.equal(seen.headers.Authorization, "Bearer k");
  assert.equal(seen.redirect, "error");
  assert.equal(seen.credentials, "omit");
  assert.equal(seen.targetAddressSpace, "local");
});

test("a reply cannot carry the key or the address further", async () => {
  const c = { ...own, key: "k3y-9f2" }, call = { method: "GET", path: "/v1/models", timeoutMs: 1000 };
  const echo = `bad Bearer k3y-9f2 at ${own.base}/v1/models`;
  assert.deepEqual(await request(c, call, answer(401, echo)), { status: 401, text: "" });
  const { text } = await request(c, call, answer(200, echo));
  assert.ok(!text.includes("k3y-9f2") && !text.includes(own.base), text);
});

test("a saved key goes only to the address it was saved with", () => {
  const saved = { ...own, key: "k" }, ask = { ...own, key: "", keepKey: true };
  assert.deepEqual(shownChoice(saved), { ...own, key: "", hasKey: true });
  assert.equal(shownChoice(own).hasKey, false);
  assert.equal(withSavedKey(ask, saved).key, "k");
  assert.equal(withSavedKey({ ...ask, base: own.base + "/v1/" }, saved).key, "k");
  assert.equal(withSavedKey({ ...ask, base: "http://192.168.1.99:1" }, saved).key, "");
  assert.equal(withSavedKey({ ...ask, keepKey: false }, saved).key, "");
  assert.equal(withSavedKey({ ...ask, key: "new" }, saved).key, "new");
});

test("no answer is a status, never the address", async () => {
  const call = { method: "GET", path: "/v1/models", timeoutMs: 20 };
  const gone = await request(own, call, async () => { throw new TypeError("cannot reach " + own.base); });
  assert.equal(gone.status, 0);
  assert.ok(!gone.text.includes("192.168"));
  const slow = await request(own, call, (_, { signal }) => new Promise((_, no) => {
    const alive = setTimeout(() => {}, 1000);
    signal.addEventListener("abort", () => { clearTimeout(alive); no(signal.reason); });
  }));
  assert.deepEqual(slow, { status: 0, text: "timed out" });
});

test("the test says what works and what to check", async () => {
  const run = (f, choice = own, state = "granted") => testServer(choice, "https://toy.example", f, async () => state);
  const good = await run(list);
  assert.ok(good.ok);
  assert.deepEqual(good.models, ["gemma3:4b", "qwen3"]);
  assert.match((await run(list, { ...own, model: "nope" })).message, /no model named “nope”/);
  assert.match((await run(down)).message, /OLLAMA_ORIGINS=https:\/\/toy\.example/);
  assert.match((await run(down, own, "denied")).message, /site's settings/);
  const waiting = async () => { throw new DOMException("signal timed out", "TimeoutError"); };
  assert.match((await run(waiting, own, "prompt")).message, /Press Allow/);
  assert.match((await run(answer(401, ""))).message, /API key/);
  assert.match((await run(answer(404, ""))).message, /HTTP 404/);
  assert.match((await run(answer(200, "<html>"))).message, /not with a model list/);
  assert.match((await run(answer(200, { data: [] }))).message, /no models yet/);
});

test("a server with no model the toy would pick asks for a name", async () => {
  const only = answer(200, { data: [{ id: "Qwen2.5-Coder" }, { id: "deepseek-r1" }] });
  const r = await testServer(own, "https://toy.example", only);
  assert.ok(!r.ok);
  assert.match(r.message, /Type the name/);
  assert.ok((await testServer({ ...own, model: "deepseek-r1" }, "https://toy.example", only)).ok);
  const cpp = readFileSync(new URL("../../toy/brain/src/llm.cpp", import.meta.url), "utf8");
  const words = /nonChat = \{([^}]*)\}/.exec(cpp)[1].match(/"([^"]+)"/g).map((w) => w.slice(1, -1));
  assert.deepEqual(NOT_CHAT, words);
});

test("toy-sim's own test of a server is read the same way", () => {
  assert.equal(readModels(own, { status: 200, text: '{"data":[{"id":"qwen3"}]}' }).ok, true);
  assert.equal(readModels(own, { status: 401, text: "" }).message, "The server refused (HTTP 401). Check the API key.");
  assert.equal(readModels({ ...own, model: "x" }, { status: 200, text: '{"data":[{"id":"qwen3"}]}' }).ok, false);
});
