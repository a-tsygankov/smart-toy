// The hosted simulator's Worker (ADR 0004, option A).
//
// - Serves the toy (static files in public/) only to signed-in reviewers.
// - Gives every reviewer their own toy memory: the brain's storage blobs
//   (profile and memories, voice, a grown-up's marks) live in D1 under the
//   reviewer's identity, so each person meets their own toy on any device.
// - Holds the LLM keys: the brain in the browser sends provider requests to
//   /api/llm, which checks the host, adds the key and caps calls per reviewer.
//   Workers AI goes through the AI binding and needs no key.
//
// Identity: Cloudflare Access (when ACCESS_TEAM_DOMAIN and ACCESS_AUD are
// set) or a name + shared passcode login (SIM_PASSCODE secret).

export interface Env {
	ASSETS: Fetcher;
	DB: D1Database;
	AI: Ai;
	SIM_PASSCODE?: string;
	ACCESS_TEAM_DOMAIN?: string;
	ACCESS_AUD?: string;
	LLM_CALLS_PER_DAY?: string;
	GROQ_API_KEY?: string;
	GEMINI_API_KEY?: string;
	OPENROUTER_API_KEY?: string;
	// Bearer token for GET /api/comments/export (the daily feedback analysis).
	FEEDBACK_EXPORT_TOKEN?: string;
	// The git commit this Worker was deployed from (set by the deploy workflow).
	BUILD_SHA?: string;
}

const COOKIE = "toy_session";
const SESSION_DAYS = 30;
const STORAGE_KEY = /^brain\.[a-z0-9_.-]{1,40}$/; // brain.profile, brain.voice, brain.feedback
const MAX_BLOB = 1024 * 1024; // brain.before_import is a whole saved toy, up to 900 KB

// The two headers that make the page cross-origin isolated, which the
// WebAssembly threads (SharedArrayBuffer) need.
function isolate(res: Response): Response {
	const r = new Response(res.body, res);
	r.headers.set("Cross-Origin-Opener-Policy", "same-origin");
	r.headers.set("Cross-Origin-Embedder-Policy", "require-corp");
	r.headers.set("Cross-Origin-Resource-Policy", "same-origin");
	r.headers.set("X-Content-Type-Options", "nosniff");
	return r;
}

function json(data: unknown, status = 200): Response {
	return isolate(
		new Response(JSON.stringify(data), {
			status,
			headers: { "content-type": "application/json; charset=utf-8", "cache-control": "no-store" },
		}),
	);
}

// ------------------------------------------------------------------ identity

const enc = new TextEncoder();

function b64url(bytes: Uint8Array): string {
	let s = "";
	for (const b of bytes) s += String.fromCharCode(b);
	return btoa(s).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

function fromB64url(s: string): Uint8Array {
	const b = atob(s.replace(/-/g, "+").replace(/_/g, "/") + "===".slice((s.length + 3) % 4));
	return Uint8Array.from(b, (c) => c.charCodeAt(0));
}

async function hmac(secret: string, data: string): Promise<string> {
	const key = await crypto.subtle.importKey("raw", enc.encode(secret), { name: "HMAC", hash: "SHA-256" }, false, [
		"sign",
	]);
	return b64url(new Uint8Array(await crypto.subtle.sign("HMAC", key, enc.encode(data))));
}

function timingSafeEqual(a: string, b: string): boolean {
	if (a.length !== b.length) return false;
	let d = 0;
	for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i);
	return d === 0;
}

// A reviewer's name as the key of their memory: trimmed, lower case, letters,
// digits and a few separators, at most 64 characters.
export function normalizeUser(name: string): string {
	return name
		.trim()
		.toLowerCase()
		.replace(/\s+/g, " ")
		.replace(/[^\p{L}\p{N} @._-]/gu, "")
		.slice(0, 64);
}

async function makeSession(env: Env, user: string): Promise<string> {
	const exp = Date.now() + SESSION_DAYS * 86400_000;
	const body = `${b64url(enc.encode(user))}.${exp}`;
	return `${body}.${await hmac(env.SIM_PASSCODE!, body)}`;
}

async function readSession(env: Env, cookie: string | null): Promise<string | null> {
	if (!cookie || !env.SIM_PASSCODE) return null;
	const m = cookie.match(new RegExp(`(?:^|;\\s*)${COOKIE}=([^;]+)`));
	if (!m) return null;
	const [u, exp, sig] = m[1].split(".");
	if (!u || !exp || !sig) return null;
	if (!timingSafeEqual(sig, await hmac(env.SIM_PASSCODE, `${u}.${exp}`))) return null;
	if (Number(exp) < Date.now()) return null;
	return new TextDecoder().decode(fromB64url(u));
}

let accessKeys: { at: number; keys: JsonWebKey[] } | null = null;

// Cloudflare Access puts a signed JWT on every request it lets through.
async function accessUser(env: Env, req: Request): Promise<string | null> {
	const token = req.headers.get("cf-access-jwt-assertion");
	if (!token || !env.ACCESS_TEAM_DOMAIN || !env.ACCESS_AUD) return null;
	const [h, p, s] = token.split(".");
	if (!h || !p || !s) return null;
	const header = JSON.parse(new TextDecoder().decode(fromB64url(h)));
	const payload = JSON.parse(new TextDecoder().decode(fromB64url(p)));
	if (!accessKeys || Date.now() - accessKeys.at > 3600_000) {
		const r = await fetch(`https://${env.ACCESS_TEAM_DOMAIN}/cdn-cgi/access/certs`);
		accessKeys = { at: Date.now(), keys: ((await r.json()) as { keys: JsonWebKey[] }).keys };
	}
	const jwk = accessKeys.keys.find((k) => (k as { kid?: string }).kid === header.kid);
	if (!jwk) return null;
	const key = await crypto.subtle.importKey("jwk", jwk, { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" }, false, [
		"verify",
	]);
	const ok = await crypto.subtle.verify("RSASSA-PKCS1-v1_5", key, fromB64url(s), enc.encode(`${h}.${p}`));
	const aud: string[] = Array.isArray(payload.aud) ? payload.aud : [payload.aud];
	if (!ok || !aud.includes(env.ACCESS_AUD) || payload.exp * 1000 < Date.now()) return null;
	return typeof payload.email === "string" ? normalizeUser(payload.email) : null;
}

async function whoIs(env: Env, req: Request): Promise<string | null> {
	return (await accessUser(env, req)) ?? (await readSession(env, req.headers.get("cookie")));
}

// Where to go after signing in: the toy, or the parent app.
export function safeNext(v: unknown): string {
	return v === "/parent/" || v === "/report/" ? v : "/";
}

function loginPage(message = "", status = 200, next: unknown = "/"): Response {
	const html = `<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart toy simulator · sign in</title><link rel="stylesheet" href="/style.css"></head>
<body class="login"><main>
<h1>Smart toy simulator</h1>
<p>For grown-up reviewers. Please don't bring a child to this page, and don't type real children's names or details.</p>
<form method="post" action="/login">
<label>Your name or email <input name="user" autocomplete="username" required maxlength="64"></label>
<label>Passcode <input name="passcode" type="password" autocomplete="current-password" required></label>
<input type="hidden" name="next" value="${safeNext(next)}">
<button type="submit">Sign in</button>
${message ? `<p class="error">${message}</p>` : ""}
</form>
<p class="dim">Your toy remembers you by this name: sign in with the same name on another device to meet the same toy.</p>
</main></body></html>`;
	return isolate(new Response(html, { status, headers: { "content-type": "text/html; charset=utf-8" } }));
}

// ------------------------------------------------------------------ storage

// D1 hands BLOBs back as an ArrayBuffer or as an array of byte values.
function bytes(v: ArrayBuffer | number[] | Uint8Array): Uint8Array {
	return v instanceof Uint8Array ? v : new Uint8Array(v as ArrayBuffer);
}

// The toy page's own toy, each blob with the version it sends back when it saves.
export async function listVersioned(env: Env, user: string): Promise<Record<string, { value: string; updated: string }>> {
	const rows = await env.DB.prepare("SELECT key, value, updated_at FROM blobs WHERE user = ?").bind(user).all<BlobRow>();
	return Object.fromEntries(rows.results.map((r) => [r.key, { value: b64url(bytes(r.value)), updated: r.updated_at }]));
}

// The same without versions, for pages from before December 24, 2026 that are still open.
async function listBlobs(env: Env, user: string): Promise<Record<string, string>> {
	const rows = await env.DB.prepare("SELECT key, value FROM blobs WHERE user = ?").bind(user).all<{
		key: string;
		value: ArrayBuffer | number[];
	}>();
	const out: Record<string, string> = {};
	for (const r of rows.results) out[r.key] = b64url(bytes(r.value));
	return out;
}

// ------------------------------------------------------------------ parent app (ADR 0008)

interface BlobRow {
	key: string;
	value: ArrayBuffer | number[];
	updated_at: string;
}

// The signed-in grown-up's toy blobs as text, each with the version (updated_at)
// the parent app sends back as x-base-updated when it saves.
export async function parentState(
	env: Env,
	user: string,
): Promise<{ user: string; build: string; blobs: Record<string, { text: string; updated: string }> }> {
	const rows = await env.DB.prepare("SELECT key, value, updated_at FROM blobs WHERE user = ?").bind(user).all<BlobRow>();
	const blobs: Record<string, { text: string; updated: string }> = {};
	const dec = new TextDecoder();
	for (const r of rows.results) blobs[r.key] = { text: dec.decode(bytes(r.value)), updated: r.updated_at };
	return { user, build: env.BUILD_SHA ?? "", blobs };
}

// 409 with the current text when the blob changed since the parent app read it
// ("" = it did not exist then). Null when the save may go ahead.
async function staleBase(env: Env, user: string, key: string, base: string): Promise<Response | null> {
	const row = await env.DB.prepare("SELECT value, updated_at FROM blobs WHERE user = ? AND key = ?")
		.bind(user, key)
		.first<{ value: ArrayBuffer | number[]; updated_at: string }>();
	const current = row?.updated_at ?? "";
	if (current === base) return null;
	return json(
		{ error: "changed", updated: current, text: row ? new TextDecoder().decode(bytes(row.value)) : "" },
		409,
	);
}

// This grown-up's own marks and comments, newest first, without the heavy
// context (screenshots, logs, LLM traces).
export async function parentHistory(env: Env, user: string, url: URL): Promise<unknown[]> {
	const limit = Math.min(Math.max(Number(url.searchParams.get("limit")) || 100, 1), 200);
	const rows = await env.DB.prepare(
		`SELECT id, created_at, kind, category, text, better, line, source FROM comments
		 WHERE user = ? ORDER BY id DESC LIMIT ?`,
	)
		.bind(user, limit)
		.all();
	return rows.results;
}

const FORGOTTEN = "[forgotten]";
const FORGET_BATCH = 5; // a row can hold half a megabyte: the parent app asks again for the next ones
// Words that say nothing about which fact it is.
const PLAIN = new Set(["есть", "был", "была", "живёт", "живет", "любит", "нравится", "зовут", "его", "она", "the", "has", "have", "had", "likes", "loves", "called", "named", "his", "her", "and", "lives"]);

const wordsOf = (s: string) => s.toLowerCase().match(/[\p{L}\p{N}]+/gu) ?? [];

// Takes one forgotten fact out of a string or of the strings in a JSON value.
// Its own words go wherever they stand; a line of talk goes as a whole when it
// holds every telling word of the fact ("у меня есть собака Рекс"). The same
// thing said in quite other words stays.
export function forgetIn(text: string): (v: unknown) => unknown {
	const escape = (s: string) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
	const inJson = JSON.stringify(text).slice(1, -1); // as it stands in a cut-off JSON text
	const exact = new RegExp(`(?<![\\p{L}\\p{N}])(?:${[...new Set([inJson, text])].map(escape).join("|")})(?![\\p{L}\\p{N}])`, "giu");
	const all = [...new Set(wordsOf(text).filter((w) => w.length >= 3))];
	const telling = all.filter((w) => !PLAIN.has(w));
	// Without the ending: "собаку" is "собака".
	const stems = (telling.length >= 2 ? telling : all).map((w) => (w.length <= 4 ? w : w.slice(0, Math.min(5, w.length - 1))));
	const tells = (line: string) => {
		if (stems.length < 2 || line.length > 400) return false;
		const said = wordsOf(line);
		return stems.every((s) => said.some((w) => w.startsWith(s)));
	};
	const clean = (v: unknown): unknown => {
		if (Array.isArray(v)) return v.map(clean);
		if (v && typeof v === "object") return Object.fromEntries(Object.entries(v).map(([k, x]) => [k, clean(x)]));
		if (typeof v !== "string") return v;
		if (/^\s*[[{]/.test(v)) {
			// A request to a model is kept as the JSON text it was.
			try {
				const was = JSON.parse(v), now = clean(was);
				return JSON.stringify(now) === JSON.stringify(was) ? v : JSON.stringify(now);
			} catch {}
		}
		return v.replace(exact, FORGOTTEN).split("\n").map((l) => (tells(l) ? FORGOTTEN : l)).join("\n");
	};
	return clean;
}

// Forget in the parent app: {texts, after} clears these facts from the next few
// of the grown-up's own marks and comments, {after, more} says where to go on.
// Only rows stored since migration 0010; what the grown-up wrote stays.
export async function forgetInComments(env: Env, user: string, req: Request): Promise<Response> {
	const b = (await req.json().catch(() => null)) as { texts?: unknown; after?: unknown } | null;
	const texts = Array.isArray(b?.texts) ? b.texts.filter((t): t is string => typeof t === "string" && t.trim() !== "" && t.length <= 1000) : [];
	if (!texts.length || texts.length > 300) return json({ error: "which facts?" }, 400);
	const after = Number(b?.after) || 0;
	const rows = await env.DB.prepare("SELECT id, line, state, log, llm FROM comments WHERE user = ? AND forgettable = 1 AND id > ? ORDER BY id LIMIT ?")
		.bind(user, after, FORGET_BATCH)
		.all<{ id: number; line: string; state: string; log: string; llm: string }>();
	const cleaners = texts.map(forgetIn);
	const clean = (v: string) => cleaners.reduce((s, f) => f(s) as string, v);
	let cleared = 0;
	for (const r of rows.results) {
		const now = { line: clean(r.line), state: clean(r.state), log: clean(r.log), llm: clean(r.llm) };
		if (now.line === r.line && now.state === r.state && now.log === r.log && now.llm === r.llm) continue;
		// It was talked about here, so the pictures may show it: they go too.
		const turns = (s: string) => {
			try {
				return JSON.stringify(JSON.parse(s).turns);
			} catch {
				return s;
			}
		};
		const talked = now.line !== r.line || now.log !== r.log || turns(now.state) !== turns(r.state);
		await env.DB.prepare(
			`UPDATE comments SET line = ?, state = ?, log = ?, llm = ?${talked ? ", screenshot = '', screenshot_now = '', screenshot_window = ''" : ""} WHERE id = ? AND user = ?`,
		)
			.bind(now.line, now.state, now.log, now.llm, r.id, user)
			.run();
		cleared++;
	}
	const last = rows.results.at(-1)?.id ?? after;
	return json({ cleared, after: last, more: rows.results.length === FORGET_BATCH });
}

// ------------------------------------------------------------------ LLM proxy

interface Provider {
	name: string;
	hosts: string[];
	key: (env: Env) => string | undefined;
}

const PROVIDERS: Provider[] = [
	{ name: "groq", hosts: ["api.groq.com"], key: (e) => e.GROQ_API_KEY },
	{ name: "openrouter", hosts: ["openrouter.ai"], key: (e) => e.OPENROUTER_API_KEY },
	{ name: "gemini", hosts: ["generativelanguage.googleapis.com"], key: (e) => e.GEMINI_API_KEY },
];

// Workers AI models offered to the brain (its preference list picks one).
const WORKERS_AI_MODELS = ["@cf/meta/llama-3.3-70b-instruct-fp8-fast", "@cf/meta/llama-3.1-8b-instruct-fast"];

export function providersFor(env: Env): string[] {
	const names: string[] = env.AI ? ["cloudflare"] : [];
	for (const p of PROVIDERS) if (p.key(env)) names.push(p.name);
	return names;
}

async function countCall(env: Env, user: string): Promise<boolean> {
	const day = new Date().toISOString().slice(0, 10);
	const cap = Number(env.LLM_CALLS_PER_DAY || "400");
	const row = await env.DB.prepare(
		`INSERT INTO usage (user, day, llm_calls) VALUES (?, ?, 1)
		 ON CONFLICT (user, day) DO UPDATE SET llm_calls = llm_calls + 1 RETURNING llm_calls`,
	)
		.bind(user, day)
		.first<{ llm_calls: number }>();
	return (row?.llm_calls ?? 0) <= cap;
}

async function workersAi(env: Env, target: URL, req: Request): Promise<Response> {
	// The brain speaks the OpenAI-style REST API; answer it from the binding.
	if (req.method === "GET" && target.pathname.includes("/models")) {
		return json({ success: true, result: WORKERS_AI_MODELS.map((name) => ({ name })) });
	}
	if (req.method === "POST" && target.pathname.endsWith("/chat/completions")) {
		const body = (await req.json()) as {
			model?: string;
			messages: { role: string; content: string }[];
			max_tokens?: number;
			temperature?: number;
		};
		const model = WORKERS_AI_MODELS.includes(body.model ?? "") ? body.model! : WORKERS_AI_MODELS[0];
		try {
			const out = (await env.AI.run(model as Parameters<Ai["run"]>[0], {
				messages: body.messages,
				max_tokens: Math.min(body.max_tokens ?? 400, 800),
				temperature: body.temperature,
			} as never)) as { response?: unknown; choices?: unknown };
			if (out && Array.isArray(out.choices)) return json(out);
			const text = typeof out?.response === "string" ? out.response : JSON.stringify(out?.response ?? "");
			return json({ model, choices: [{ index: 0, message: { role: "assistant", content: text } }] });
		} catch (e) {
			const msg = String(e);
			return json({ error: { message: msg } }, /429|capacity|limit/i.test(msg) ? 429 : 502);
		}
	}
	return json({ error: { message: "not supported" } }, 404);
}

async function llmProxy(env: Env, req: Request, user: string): Promise<Response> {
	const raw = new URL(req.url).searchParams.get("url") ?? "";
	let target: URL;
	try {
		target = new URL(raw);
	} catch {
		return json({ error: { message: "bad url" } }, 400);
	}
	if (target.protocol !== "https:") return json({ error: { message: "https only" } }, 400);
	const isModels = req.method === "GET";
	if (!isModels && !(await countCall(env, user))) {
		return isolate(
			new Response(JSON.stringify({ error: { message: "daily limit for this reviewer reached" } }), {
				status: 429,
				headers: { "content-type": "application/json", "retry-after": "3600" },
			}),
		);
	}
	if (target.hostname === "api.cloudflare.com") return workersAi(env, target, req);
	const p = PROVIDERS.find((x) => x.hosts.includes(target.hostname));
	const key = p?.key(env);
	if (!p || !key) return json({ error: { message: "provider not configured" } }, 401);
	const res = await fetch(target.toString(), {
		method: req.method,
		headers: { "content-type": "application/json", authorization: `Bearer ${key}` },
		body: req.method === "GET" ? undefined : await req.text(),
	});
	const out = new Response(res.body, {
		status: res.status,
		headers: { "content-type": res.headers.get("content-type") ?? "application/json" },
	});
	const ra = res.headers.get("retry-after");
	if (ra) out.headers.set("retry-after", ra);
	return isolate(out);
}

// ------------------------------------------------------------------ comments

const MAX_COMMENT = 1400 * 1024; // the whole JSON body, screenshots included
const MAX_SHOT = 300 * 1024;
// mark: an ADR 0003 mark on a toy line; comment: a comment on any line of the
// conversation (source "child": what the child said, "llm": the brain's note);
// general: a comment not about one line (line and source empty).
const KINDS = new Set(["mark", "comment", "general"]);

function str(v: unknown, max: number): string {
	return typeof v === "string" ? v.slice(0, max) : "";
}

function jsonField(v: unknown, max: number, fallback: string): string {
	if (v === undefined || v === null) return fallback;
	const s = JSON.stringify(v);
	return s.length <= max ? s : JSON.stringify({ truncated: true, head: s.slice(0, max) });
}

function shot(v: unknown): string {
	const s = str(v, MAX_SHOT + 1);
	return /^data:image\/(png|jpeg|webp);base64,[A-Za-z0-9+/=]+$/.test(s) && s.length <= MAX_SHOT ? s : "";
}

// A reviewer's comment (or a mark) with the context the page captured.
export async function saveComment(env: Env, user: string, req: Request): Promise<Response> {
	const raw = await req.text();
	if (raw.length > MAX_COMMENT) return json({ error: "too big" }, 413);
	let b: Record<string, unknown>;
	try {
		b = JSON.parse(raw);
	} catch {
		return json({ error: "bad json" }, 400);
	}
	const kind = str(b.kind, 16);
	if (!KINDS.has(kind)) return json({ error: "unknown kind" }, 400);
	const text = str(b.text, 2000);
	if (kind !== "mark" && !text.trim()) return json({ error: "empty comment" }, 400);
	const row = await env.DB.prepare(
		`INSERT INTO comments (created_at, user, kind, category, text, better, line, source, build, state, log, llm, screenshot, screenshot_now, screenshot_window, forgettable)
		 VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1) RETURNING id`,
	)
		.bind(
			new Date().toISOString(),
			user,
			kind,
			str(b.category, 32),
			text,
			str(b.better, 1000),
			str(b.line, 1000),
			str(b.source, 120),
			env.BUILD_SHA ?? "",
			jsonField(b.state, 128 * 1024, "{}"),
			jsonField(b.log, 128 * 1024, "[]"),
			jsonField(b.llm, 200 * 1024, "[]"),
			shot(b.screenshot),
			shot(b.screenshotNow),
			shot(b.screenshotWindow),
		)
		.first<{ id: number }>();
	return json({ ok: true, id: row?.id });
}

// New comments for the daily analysis: GET /api/comments/export?after=<id>&limit=50&screenshots=0
// with "Authorization: Bearer <FEEDBACK_EXPORT_TOKEN>". Oldest first; pass the
// last id back as after= to page.
export async function exportComments(env: Env, req: Request): Promise<Response> {
	const auth = req.headers.get("authorization") ?? "";
	const want = env.FEEDBACK_EXPORT_TOKEN ? `Bearer ${env.FEEDBACK_EXPORT_TOKEN}` : "";
	if (!want || !timingSafeEqual(await hmac("cmp", auth), await hmac("cmp", want))) {
		return json({ error: "export token required" }, 401);
	}
	const q = new URL(req.url).searchParams;
	const after = Math.max(0, Number(q.get("after") ?? "0") || 0);
	const limit = Math.min(200, Math.max(1, Number(q.get("limit") ?? "50") || 50));
	const shots = q.get("screenshots") !== "0";
	const cols = shots ? "*" : "id, created_at, user, kind, category, text, better, line, source, build, state, log, llm";
	const rows = await env.DB.prepare(`SELECT ${cols} FROM comments WHERE id > ? ORDER BY id LIMIT ?`)
		.bind(after, limit)
		.all<Record<string, unknown>>();
	const parse = (v: unknown) => {
		try {
			return JSON.parse(String(v));
		} catch {
			return v;
		}
	};
	const comments: Record<string, unknown>[] = rows.results.map((r) => ({
		...r,
		state: parse(r.state),
		log: parse(r.log),
		llm: parse(r.llm),
	}));
	const last = comments.length ? Number(comments[comments.length - 1].id) : after;
	return json({ after, last, more: comments.length === limit, comments });
}

// ------------------------------------------------------------------ recorded runs (ADR 0014)

// Written conversations played to language models. They hold no real child's
// talk, so every reviewer sees all of them; only their author deletes them.
const MAX_RUN = 1800 * 1024; // D1 keeps at most 2 MB in a row
const RUN_ID = /^[A-Za-z0-9_-]{1,80}$/;

export async function runs(env: Env, user: string, req: Request, id: string): Promise<Response> {
	if (id) {
		if (!RUN_ID.test(id)) return json({ error: "unknown run" }, 404);
		if (req.method === "GET") {
			const row = await env.DB.prepare("SELECT record FROM runs WHERE id = ?").bind(id).first<{ record: string }>();
			return row ? json(JSON.parse(row.record)) : json({ error: "This run is no longer here." }, 404);
		}
		if (req.method === "DELETE") {
			const row = await env.DB.prepare("DELETE FROM runs WHERE id = ? AND user = ? RETURNING id").bind(id, user).first();
			return row ? json({ ok: true }) : json({ error: "Only the reviewer who made a run can delete it." }, 403);
		}
		return json({ error: "method" }, 405);
	}
	if (req.method === "GET") {
		const rows = await env.DB.prepare("SELECT head FROM runs ORDER BY id DESC LIMIT 1000").all<{ head: string }>();
		return json(rows.results.map((r) => JSON.parse(r.head)));
	}
	if (req.method !== "POST") return json({ error: "method" }, 405);
	const raw = await req.text();
	if (new TextEncoder().encode(raw).length > MAX_RUN) return json({ error: "The run is too big to keep." }, 413);
	let record: { format?: unknown; head?: { id?: unknown; build?: unknown }; turns?: unknown };
	try {
		record = JSON.parse(raw);
	} catch {
		return json({ error: "bad json" }, 400);
	}
	const head = record?.head;
	if (record?.format !== 1 || !Array.isArray(record.turns) || typeof head?.id !== "string" || !RUN_ID.test(head.id))
		return json({ error: "This is not a recorded run." }, 400);
	head.build ||= env.BUILD_SHA ?? "";
	const text = JSON.stringify(record);
	const added = await env.DB.prepare(
		"INSERT INTO runs (id, user, created_at, head, record) VALUES (?, ?, ?, ?, ?) ON CONFLICT (id) DO NOTHING RETURNING id",
	)
		.bind(head.id, user, new Date().toISOString(), JSON.stringify(head), text)
		.first();
	// The same run again (opened from a file) changes nothing.
	if (!added && (await env.DB.prepare("SELECT record FROM runs WHERE id = ?").bind(head.id).first<{ record: string }>())?.record !== text)
		return json({ error: "Another run has this id already." }, 409);
	return json({ ok: true, id: head.id });
}

// ------------------------------------------------------------------ what the runs found

// The report at /report/: problems with their state, and how each line of the
// written conversations went, by model and build. Every reviewer may change it.
const CAUSES = ["toy", "instructions", "model"];
const STATES = ["open", "fixed", "dropped"];
const REPORT_RUNS = 400; // the newest runs that are looked at

export async function findings(env: Env, user: string, req: Request, id: string): Promise<Response> {
	if (req.method === "GET" && !id) {
		const [list, lines] = await Promise.all([
			env.DB.prepare("SELECT * FROM findings ORDER BY changed_at DESC, rowid").all(),
			// A try went well when everything expected of that line came true.
			env.DB.prepare(
				`SELECT json_extract(r.head, '$.scenario.id') AS scenario, json_extract(r.head, '$.scenario.title') AS title,
				   json_extract(t.value, '$.child') AS line, json_extract(r.head, '$.llm.id') AS model, json_extract(r.head, '$.build') AS build,
				   max(json_extract(r.head, '$.at')) AS at, count(*) AS tries,
				   sum(NOT EXISTS (SELECT 1 FROM json_each(t.value, '$.checks') c WHERE NOT json_extract(c.value, '$.ok'))) AS good
				 FROM (SELECT head, record FROM runs ORDER BY id DESC LIMIT ?) r, json_each(r.record, '$.turns') t
				 WHERE json_array_length(t.value, '$.checks') > 0 AND json_extract(t.value, '$.child') <> ''
				 GROUP BY 1, 3, 4, 5`,
			).bind(REPORT_RUNS).all(),
		]);
		return json({ findings: list.results, lines: lines.results });
	}
	if (!(req.method === "POST" && !id) && !(req.method === "PATCH" && id)) return json({ error: "method" }, 405);
	let b: Record<string, unknown>;
	try {
		b = JSON.parse(await req.text());
	} catch {
		return json({ error: "bad json" }, 400);
	}
	if (!b || typeof b !== "object") return json({ error: "bad json" }, 400);
	const text = (key: string, max: number): string | null => (typeof b[key] === "string" ? (b[key] as string).trim().slice(0, max) : null);
	const now = new Date().toISOString();
	if (req.method === "POST") {
		const title = text("title", 200), cause = text("cause", 20) || "toy";
		if (!title) return json({ error: "Say what goes wrong." }, 400);
		if (!CAUSES.includes(cause)) return json({ error: "unknown cause" }, 400);
		const made = "f-" + crypto.randomUUID().slice(0, 8);
		await env.DB.prepare(
			"INSERT INTO findings (id, title, detail, cause, scenario, line, created_at, changed_at, changed_by) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
		).bind(made, title, text("detail", 2000) ?? "", cause, text("scenario", 80) ?? "", text("line", 500) ?? "", now, now, user).run();
		return json({ ok: true, id: made });
	}
	const status = text("status", 20);
	if (!status || !STATES.includes(status)) return json({ error: "unknown state" }, 400);
	// base: what the page showed, so that two reviewers do not undo each other unseen.
	const row = await env.DB.prepare(
		"UPDATE findings SET status = ?, fixed_in = ?, changed_at = ?, changed_by = ? WHERE id = ? AND changed_at = ? RETURNING id",
	).bind(status, status === "fixed" ? (text("fixed_in", 300) ?? "") : "", now, user, id, text("base", 40) ?? "").first();
	return row ? json({ ok: true }) : json({ error: "Somebody changed this meanwhile. The list is read again." }, 409);
}

// ------------------------------------------------------------------ performance log

// Load, turn times and model requests of the hosted simulator
// (docs/protocols/perf-log-v1.md): a page sends its rows about once a minute.
// No words anybody said are in them, so every reviewer sees the whole report.
const MAX_PERF = 64 * 1024;
const PERF_KEEP_DAYS = 90;
const PERF_READ = 4000; // batches in one answer, newest first

const daysAgo = (days: number): string => new Date(Date.now() - days * 86400_000).toISOString();

export async function perf(env: Env, user: string, req: Request): Promise<Response> {
	if (req.method === "GET") {
		const days = Math.min(Math.max(Number(new URL(req.url).searchParams.get("days")) || 7, 1), PERF_KEEP_DAYS);
		const found = await env.DB.prepare("SELECT rows FROM perf WHERE at >= ? ORDER BY id DESC LIMIT ?")
			.bind(daysAgo(days), PERF_READ)
			.all<{ rows: string }>();
		return json(found.results.reverse().flatMap((r) => JSON.parse(r.rows)));
	}
	if (req.method !== "POST") return json({ error: "method" }, 405);
	const raw = await req.text();
	if (raw.length > MAX_PERF) return json({ error: "too big" }, 413);
	let rows: unknown;
	try {
		rows = JSON.parse(raw);
	} catch {
		return json({ error: "bad json" }, 400);
	}
	const types = new Set(["run", "use", "turn", "call"]);
	const good = (r: unknown) => {
		const o = r as { t?: unknown; at?: unknown; run?: unknown } | null;
		return !!o && types.has(o.t as string) && typeof o.at === "string" && /^web-[\w-]{1,60}$/.test(String(o.run));
	};
	if (!Array.isArray(rows) || !rows.length || rows.length > 500 || !rows.every(good)) return json({ error: "not a performance log" }, 400);
	const started = rows.find((r: { t: string; build?: string }) => r.t === "run");
	if (started) {
		started.build = (env.BUILD_SHA ?? "").slice(0, 7);
		await env.DB.prepare("DELETE FROM perf WHERE at < ?").bind(daysAgo(PERF_KEEP_DAYS)).run();
	}
	await env.DB.prepare("INSERT INTO perf (at, user, rows) VALUES (?, ?, ?)").bind(new Date().toISOString(), user, JSON.stringify(rows)).run();
	return json({ ok: true });
}

// ------------------------------------------------------------------ router

export default {
	async fetch(req: Request, env: Env): Promise<Response> {
		const url = new URL(req.url);
		const path = url.pathname;

		if (path === "/style.css" || path === "/favicon.svg") return isolate(await env.ASSETS.fetch(req));

		if (path === "/login") {
			if (!env.SIM_PASSCODE) return loginPage("Sign-in is not set up yet (no passcode on the server).", 503);
			if (req.method !== "POST") return loginPage("", 200, url.searchParams.get("next"));
			const form = await req.formData();
			const next = safeNext(form.get("next"));
			const user = normalizeUser(String(form.get("user") ?? ""));
			const pass = String(form.get("passcode") ?? "");
			if (!user || !timingSafeEqual(await hmac("cmp", pass), await hmac("cmp", env.SIM_PASSCODE))) {
				return loginPage("Wrong name or passcode.", 401, next);
			}
			return new Response(null, {
				status: 303,
				headers: {
					location: next,
					"set-cookie": `${COOKIE}=${await makeSession(env, user)}; Path=/; Max-Age=${SESSION_DAYS * 86400}; HttpOnly; Secure; SameSite=Lax`,
				},
			});
		}
		if (path === "/logout") {
			return new Response(null, {
				status: 303,
				headers: { location: "/login", "set-cookie": `${COOKIE}=; Path=/; Max-Age=0; HttpOnly; Secure; SameSite=Lax` },
			});
		}

		// Machine access for the daily analysis, outside the reviewers' sign-in.
		if (path === "/api/comments/export" && req.method === "GET") return exportComments(env, req);

		const user = await whoIs(env, req);
		if (!user) {
			if (path.startsWith("/api/")) return json({ error: "sign in first" }, 401);
			const login = path.startsWith("/parent") ? "/login?next=/parent/" : path.startsWith("/report") ? "/login?next=/report/" : "/login";
			return new Response(null, { status: 303, headers: { location: login } });
		}

		if (path === "/api/me") {
			return json({ user, providers: providersFor(env), access: Boolean(env.ACCESS_AUD), build: env.BUILD_SHA ?? "" });
		}
		if (path === "/api/storage" && req.method === "GET")
			return json(url.searchParams.has("versions") ? await listVersioned(env, user) : await listBlobs(env, user));
		if (path.startsWith("/api/storage/")) {
			const key = decodeURIComponent(path.slice("/api/storage/".length));
			if (!STORAGE_KEY.test(key)) return json({ error: "unknown key" }, 400);
			// Both pages send the version they started from, so that an old open page cannot save over newer memory.
			const base = req.headers.get("x-base-updated");
			if (base !== null && (req.method === "PUT" || req.method === "DELETE")) {
				const conflict = await staleBase(env, user, key, base);
				if (conflict) return conflict;
			}
			if (req.method === "PUT") {
				const value = await req.arrayBuffer();
				if (value.byteLength > MAX_BLOB) return json({ error: "too big" }, 413);
				const updated = new Date().toISOString();
				await env.DB.prepare(
					`INSERT INTO blobs (user, key, value, updated_at) VALUES (?, ?, ?, ?)
					 ON CONFLICT (user, key) DO UPDATE SET value = excluded.value, updated_at = excluded.updated_at`,
				)
					.bind(user, key, value, updated)
					.run();
				return json({ ok: true, updated });
			}
			if (req.method === "DELETE") {
				await env.DB.prepare("DELETE FROM blobs WHERE user = ? AND key = ?").bind(user, key).run();
				return json({ ok: true });
			}
			return json({ error: "method" }, 405);
		}
		// Everyone's marks, for reviewers to see what others flagged.
		if (path === "/api/marks" && req.method === "GET") {
			const rows = await env.DB.prepare(
				"SELECT user, value, updated_at FROM blobs WHERE key = 'brain.feedback' ORDER BY updated_at DESC LIMIT 50",
			).all<{ user: string; value: ArrayBuffer | number[]; updated_at: string }>();
			return json(
				rows.results.map((r) => ({
					user: r.user,
					updated: r.updated_at,
					text: new TextDecoder().decode(bytes(r.value)),
				})),
			);
		}
		if (path === "/api/comments" && req.method === "POST") return saveComment(env, user, req);
		if (path === "/api/parent/state" && req.method === "GET") return json(await parentState(env, user));
		if (path === "/api/parent/forget" && req.method === "POST") return forgetInComments(env, user, req);
		if (path === "/api/parent/history" && req.method === "GET") return json(await parentHistory(env, user, url));
		if (path === "/api/runs" || path.startsWith("/api/runs/")) return runs(env, user, req, path.slice("/api/runs/".length));
		if (path === "/api/findings" || path.startsWith("/api/findings/")) return findings(env, user, req, path.slice("/api/findings/".length));
		if (path === "/api/perf") return perf(env, user, req);
		if (path === "/api/llm") return llmProxy(env, req, user);
		if (path.startsWith("/api/")) return json({ error: "not found" }, 404);

		return isolate(await env.ASSETS.fetch(req));
	},
} satisfies ExportedHandler<Env>;
