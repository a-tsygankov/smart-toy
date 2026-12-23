// The reviewer's own model server on their network: any server with the
// OpenAI-style API (Ollama, LM Studio, llama.cpp, vLLM). The page calls it
// directly, because the Worker cannot reach a home network. The address and
// the key stay in this browser and go nowhere else.
// No DOM here; tested in web/test/own-llm.test.mjs.

const KEY = "toy.llm";
const ONLINE = Object.freeze({ use: "online", base: "", model: "", key: "" });

/** What a person typed or pasted -> { base } without the API path, or { error }. */
export function parseAddress(text) {
  let s = String(text ?? "").trim();
  if (!s) return { error: "Type the server's address, for example 192.168.1.20:11434." };
  if (!/^[a-z][a-z0-9+.-]*:\/\//i.test(s)) s = "http://" + s;
  let url;
  try { url = new URL(s); } catch { return { error: "That is not a web address." }; }
  if (url.protocol !== "http:" && url.protocol !== "https:") return { error: "The address must start with http:// or https://." };
  if (url.username || url.password) return { error: "Put the key in its own box, not in the address." };
  const path = url.pathname.replace(/\/+$/, "").replace(/\/(chat\/completions|models)$/, "").replace(/\/v1$/, "").replace(/\/+$/, "");
  return { base: url.origin + path };
}

/** Chrome lets an https page call a plain http address only when told where it is. */
export function addressSpace(base) {
  const { protocol, hostname } = new URL(base);
  if (protocol !== "http:") return undefined;
  return hostname === "localhost" || hostname.endsWith(".localhost") || hostname === "[::1]" || /^127\./.test(hostname) ? "loopback" : "local";
}

/** The saved choice; anything missing or broken means the online models. */
export function loadChoice(storage) {
  try {
    const c = JSON.parse(storage.getItem(KEY));
    const { base } = parseAddress(c?.base);
    const text = (v) => (typeof v === "string" ? v.trim() : "");
    return { use: c?.use === "own" && base ? "own" : "online", base: base ?? "", model: text(c?.model), key: text(c?.key) };
  } catch { return { ...ONLINE }; }
}
export function saveChoice(storage, choice) {
  storage.setItem(KEY, JSON.stringify({ use: choice.use, base: choice.base, model: choice.model, key: choice.key }));
}

/** The saved choice for the panel: it learns that there is a key, not the key. */
export const shownChoice = ({ key, ...c }) => ({ ...c, key: "", hasKey: !!key });
/** What the panel gave, with the saved key when it asks for it and the address is the one it was saved with. */
export function withSavedKey({ keepKey, ...choice }, saved) {
  const same = !!saved.base && parseAddress(choice.base).base === saved.base;
  return { ...choice, key: choice.key || (keepKey && same ? saved.key : "") };
}

/** One call. Never throws: { status, text }, with status 0 and the reason when there was no answer. */
export async function request(choice, { method, path, body, timeoutMs }, fetcher = fetch) {
  const headers = { "Content-Type": "application/json" };
  if (choice.key) headers.Authorization = "Bearer " + choice.key;
  const init = {
    method, headers, body: body || undefined, mode: "cors", credentials: "omit", cache: "no-store", referrerPolicy: "no-referrer",
    redirect: "error", // the key must not follow a redirect to another host
    signal: AbortSignal.timeout(timeoutMs > 0 ? timeoutMs : 15000),
  };
  const space = addressSpace(choice.base);
  if (space) init.targetAddressSpace = space;
  try {
    const r = await fetcher(choice.base + path, init);
    // What a server says about a refusal can name the key or the address, and would go into comments.
    if (r.status !== 200) return { status: r.status, text: "" };
    let text = await r.text();
    for (const secret of [choice.key, choice.base]) if (secret) text = text.replaceAll(secret, "…");
    return { status: r.status, text };
  } catch (e) {
    // The browser does not say whether the server, CORS or a permission was the reason.
    return { status: 0, text: e?.name === "TimeoutError" ? "timed out" : "no answer, or the browser blocked it" };
  }
}

async function permissionState(base) {
  const name = { loopback: "loopback-network", local: "local-network" }[addressSpace(base)];
  try { return name ? (await navigator.permissions.query({ name })).state : ""; } catch { return ""; }
}

// Models the brain never picks by itself (nonChat in toy/brain/src/llm.cpp).
export const NOT_CHAT = ["whisper", "guard", "tts", "orpheus", "playai", "embed", "vision", "image", "audio", "live", "veo", "imagen", "aqa", "lora", "coder", "math", "-r1", "qwq", "safety", "moderation"];

/** Asks for the model list: { ok, message, models }. */
export async function testServer(choice, origin, fetcher = fetch, permission = permissionState) {
  // Long enough to answer the browser's question about the local network.
  const r = await request(choice, { method: "GET", path: "/v1/models", timeoutMs: 30000 }, fetcher);
  const no = (message) => ({ ok: false, message, models: [] });
  if (r.status === 0) {
    const state = await permission(choice.base);
    if (state === "prompt" && r.text === "timed out") return no("The browser is asking whether this page may reach your local network. Press Allow, then test again. If that does not help, reload the page.");
    const blocked = state === "denied"
      ? "The browser may not reach your local network: allow it in this site's settings (the icon beside the address), then test again. If it still fails, check" : "No answer. Check";
    return no(blocked + " that the server is running, that it listens on the network and not only on its own computer " +
      `(Ollama: OLLAMA_HOST=0.0.0.0), and that it allows this page (Ollama: OLLAMA_ORIGINS=${origin}). An http address needs Chrome or Edge.`);
  }
  return readModels(choice, r, ` and that it allows ${origin}`);
}

/** What an answered request for the model list says: { ok, message, models }. */
export function readModels(choice, r, orElse = "") {
  const no = (message) => ({ ok: false, message, models: [] });
  if (r.status === 401 || r.status === 403) return no(`The server refused (HTTP ${r.status}). Check the API key${orElse}.`);
  if (r.status !== 200) return no(`The server answered HTTP ${r.status} for /v1/models. Check the address.`);
  let models;
  try { models = JSON.parse(r.text).data.map((m) => m.id).filter((id) => typeof id === "string" && id); } catch { return no("Something answered, but not with a model list. Check the address."); }
  if (!models.length) return no("The server works but has no models yet.");
  if (choice.model && !models.includes(choice.model)) return { ok: false, message: `The server works but has no model named “${choice.model}”.`, models };
  if (!choice.model && models.every((m) => NOT_CHAT.some((w) => m.toLowerCase().includes(w))))
    return { ok: false, message: "The server works, but the toy would not pick any of its models by itself. Type the name of the one to use.", models };
  return { ok: true, message: `The server works: ${models.length} ${models.length === 1 ? "model" : "models"}.`, models };
}
