// The page around the toy (ADR 0004): draws the toy's screen, plays its sound,
// speaks its lines with the browser's voice, turns the reviewer's speech or
// typing into the child's words, and keeps the reviewer's toy memory on the
// server. The toy itself (core + brain) is toy-web.wasm.
"use strict";

const $ = (id) => document.getElementById(id);
const RATE = 16000;
const DISPLAY = { width: 240, height: 240, round: 1 };

let M = null; // the WebAssembly module
let voiceMode = localStorage.getItem("toy.voice") || "browser";
let lang = "ru";
let lastToyLine = "";
let lastToyShot = "";   // the toy's face when it said lastToyLine (PNG data URL)
let buildSha = "";

// The last lines of conversation and diagnostics, sent with a reviewer's
// comment so the daily analysis sees what led up to it.
const TRAIL_MAX = 120;
const trail = [];
function remember(who, text) {
  trail.push({ t: new Date().toISOString(), who, text: String(text).slice(0, 2000) });
  if (trail.length > TRAIL_MAX) trail.shift();
}
for (const level of ["warn", "error"]) {
  const orig = console[level].bind(console);
  console[level] = (...args) => {
    remember("console." + level, args.map((a) => (a instanceof Error ? a.stack || a.message : typeof a === "string" ? a : JSON.stringify(a))).join(" "));
    orig(...args);
  };
}
addEventListener("error", (e) => remember("page.error", e.message + " @ " + e.filename + ":" + e.lineno));
addEventListener("unhandledrejection", (e) => remember("page.error", String(e.reason && (e.reason.stack || e.reason))));

// ------------------------------------------------------------------ helpers
function b64ToBytes(s) {
  s = s.replace(/-/g, "+").replace(/_/g, "/");
  while (s.length % 4) s += "=";
  const bin = atob(s);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

function takeString(ptr) {
  const s = M.UTF8ToString(ptr);
  M._free(ptr);
  return s;
}

function withString(s, fn) {
  const p = M.stringToNewUTF8(s);
  try { return fn(p); } finally { M._free(p); }
}

async function api(path, init) {
  const r = await fetch(path, init);
  if (r.status === 401) { location.href = "/login"; throw new Error("signed out"); }
  return r;
}

// ------------------------------------------------------------------ storage
// Writes go back to the server, newest value per key, a moment after the toy saves.
const pendingWrites = new Map();
let writeTimer = 0;
function queueWrite(key, bytes) {
  pendingWrites.set(key, bytes);
  clearTimeout(writeTimer);
  writeTimer = setTimeout(flushWrites, 400);
}
async function flushWrites() {
  const items = [...pendingWrites];
  pendingWrites.clear();
  for (const [key, bytes] of items) {
    try {
      await api("/api/storage/" + encodeURIComponent(key), bytes === null
        ? { method: "DELETE" }
        : { method: "PUT", body: bytes, headers: { "content-type": "application/octet-stream" } });
    } catch (e) { console.warn("save failed", key, e); }
  }
  if (items.some(([k]) => k === "brain.feedback")) loadMarks();
}
addEventListener("pagehide", () => { if (pendingWrites.size) flushWrites(); });

// ------------------------------------------------------------------ sound
let audio = null, gain = null, playEnd = 0, sources = [], speakerStops = 0;
function ensureAudio() {
  if (audio) return;
  audio = new AudioContext();
  gain = audio.createGain();
  gain.connect(audio.destination);
  applyVoiceMode();
}
function applyVoiceMode() {
  if (gain) gain.gain.value = voiceMode === "babble" ? 1 : 0;
}
const audioBuf = { ptr: 0, max: 4096 };
function pumpAudio() {
  if (!audioBuf.ptr) audioBuf.ptr = M._malloc(audioBuf.max * 2);
  const stops = M._toy_speaker_stops();
  if (stops !== speakerStops) {
    speakerStops = stops;
    for (const s of sources) try { s.stop(); } catch {}
    sources = [];
    playEnd = 0;
  }
  for (;;) {
    const n = M._toy_drain_audio(audioBuf.ptr, audioBuf.max);
    if (!n) break;
    const pcm = new Int16Array(M.HEAP16.buffer, audioBuf.ptr, n).slice();
    if (!audio) { playEnd = 0; continue; }
    const buf = audio.createBuffer(1, n, RATE);
    const ch = buf.getChannelData(0);
    for (let i = 0; i < n; i++) ch[i] = pcm[i] / 32768;
    const src = audio.createBufferSource();
    src.buffer = buf;
    src.connect(gain);
    const at = Math.max(audio.currentTime + 0.03, playEnd);
    src.start(at);
    playEnd = at + n / RATE;
    sources.push(src);
    src.onended = () => { sources = sources.filter((s) => s !== src); };
    if (n < audioBuf.max) break;
  }
  const pending = audio ? Math.max(0, (playEnd - audio.currentTime) * RATE) : 0;
  M._toy_audio_pending(Math.round(pending));
}

// The browser's own voice says the toy's lines.
let voices = [];
function loadVoices() { voices = speechSynthesis.getVoices(); }
if ("speechSynthesis" in window) { loadVoices(); speechSynthesis.onvoiceschanged = loadVoices; }
function pickVoice(l) {
  const want = l === "en" ? "en" : "ru";
  const list = voices.filter((v) => v.lang.toLowerCase().startsWith(want));
  return list.find((v) => /google|natural|online/i.test(v.name)) || list[0] || null;
}
function sayLine(text, l) {
  if (voiceMode !== "browser" || !("speechSynthesis" in window) || !text) return;
  const u = new SpeechSynthesisUtterance(text);
  u.lang = l === "en" ? "en-US" : "ru-RU";
  const v = pickVoice(l);
  if (v) u.voice = v;
  u.pitch = 1.35; // a little cartoonish, like the simulator's +3 semitones
  u.rate = 1.0;
  speechSynthesis.speak(u);
}
function hush() { if ("speechSynthesis" in window) speechSynthesis.cancel(); }

// ------------------------------------------------------------------ screen
const canvas = $("screen");
const ctx = canvas.getContext("2d");
function drawFrame() {
  const ptr = M._toy_frame();
  if (ptr) {
    const w = M._toy_frame_width(), h = M._toy_frame_height();
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    const img = new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, ptr, w * h * 4).slice(), w, h);
    ctx.putImageData(img, 0, 0);
  }
  requestAnimationFrame(drawFrame);
}

// ------------------------------------------------------------------ conversation
const log = $("log");
function addLine(who, text) {
  if (who === "llm" && !/^intent=|^\(offline|^\(concern/.test(text)) return; // keep the provider chatter out
  const li = document.createElement("li");
  li.className = who;
  const w = document.createElement("span");
  w.className = "who";
  w.textContent = who === "toy" ? "Toy" : who === "child" ? "Child" : "LLM";
  const t = document.createElement("span");
  t.className = "text";
  t.textContent = text;
  li.append(w, t);
  if (who === "toy") {
    lastToyLine = text;
    // The face a moment after the line starts, when the mood has settled.
    setTimeout(() => { if (lastToyLine === text) lastToyShot = snapshot(); }, 250);
    for (const b of log.querySelectorAll("button.markbtn")) b.remove();
    const b = document.createElement("button");
    b.className = "markbtn";
    b.textContent = "Mark";
    b.title = "Mark this line as wrong for a child";
    b.onclick = () => openMark(text);
    li.append(b);
  }
  log.append(li);
  log.scrollTop = log.scrollHeight;
}

function handleEvents() {
  const events = JSON.parse(takeString(M._toy_take_events()));
  for (const e of events) {
    if (e.type === "log") { remember(e.a, e.b); addLine(e.a, e.b); }
    else if (e.type === "say") { $("caption").textContent = e.a; lang = e.b || lang; sayLine(e.a, e.b); }
    else if (e.type === "hush") { remember("toy", "(hush)"); hush(); }
    else if (e.type === "store") queueWrite(e.a, b64ToBytes(e.b));
    else if (e.type === "remove") queueWrite(e.a, null);
  }
}

let statusTimer = 0;
function showStatus() {
  const s = JSON.parse(takeString(M._toy_status()));
  lang = s.lang || lang;
  const rows = [
    ["Child", s.child || "–"], ["Toy's name", s.toy || "–"], ["Age", s.age || "–"],
    ["Colour", s.colour || "–"], ["Animal", s.animal || "–"], ["Memories", s.memories],
    ["Band", s.band], ["Your marks", s.marks], ["Toy is", s.mode], ["Language", s.lang],
  ];
  const dl = $("profile");
  dl.replaceChildren(...rows.flatMap(([k, v]) => {
    const dt = document.createElement("dt"); dt.textContent = k;
    const dd = document.createElement("dd"); dd.textContent = String(v); dd.style.margin = "0";
    return [dt, dd];
  }));
  $("mute").classList.toggle("active", s.muted);
  $("langRu").classList.toggle("active", s.lang !== "en");
  $("langEn").classList.toggle("active", s.lang === "en");
}

// ------------------------------------------------------------------ talking
const Recognition = window.SpeechRecognition || window.webkitSpeechRecognition;
let rec = null, holding = false, heard = "";
function hearingNote() {
  $("hearing").textContent = Recognition
    ? "Hold the button and speak (your browser's speech recognition), or type."
    : "This browser has no speech recognition: type what the child says.";
}
function startTalk(ev) {
  ev.preventDefault();
  ensureAudio();
  if (holding) return;
  holding = true;
  heard = "";
  $("talk").classList.add("on");
  $("talk").textContent = "Listening… let go when done";
  hush();
  M._toy_press(0); // squeeze down
  if (Recognition) {
    rec = new Recognition();
    rec.lang = lang === "en" ? "en-US" : "ru-RU";
    rec.interimResults = true;
    rec.continuous = true;
    rec.onresult = (e) => {
      heard = "";
      for (let i = 0; i < e.results.length; i++) heard += e.results[i][0].transcript;
      $("caption").textContent = "… " + heard;
    };
    rec.onerror = (e) => console.warn("recognition", e.error);
    rec.onend = () => finishTalk();
    try { rec.start(); } catch (e) { console.warn(e); }
  }
}
function endTalk(ev) {
  if (!holding) return;
  ev && ev.preventDefault();
  $("talk").textContent = "…";
  if (rec) { try { rec.stop(); } catch { finishTalk(); } } else finishTalk();
}
function finishTalk() {
  if (!holding) return;
  holding = false;
  rec = null;
  $("talk").classList.remove("on");
  $("talk").textContent = "Hold to talk";
  withString(heard.trim(), (p) => M._toy_child_says(p, 0));
  M._toy_press(1); // squeeze up: the turn goes to the brain
}

function sayTyped(text) {
  text = text.trim();
  if (!text) return;
  ensureAudio();
  hush();
  withString(text, (p) => M._toy_child_says(p, 1));
}

// ------------------------------------------------------------------ marks
function openMark(line) {
  $("markLine").textContent = "“" + line + "”";
  $("note").value = "";
  $("better").value = "";
  $("mark").hidden = false;
  $("reason").focus();
}
$("markCancel").onclick = () => { $("mark").hidden = true; };
$("mark").onsubmit = (e) => {
  e.preventDefault();
  const msg = withString($("reason").value, (r) => withString($("note").value, (n) =>
    withString($("better").value, (b) => takeString(M._toy_mark(r, n, b)))));
  $("mark").hidden = true;
  addLine("llm", "(" + msg + ")");
  $("hearing").textContent = msg;
  if (msg.startsWith("Marked")) {
    sendComment({ kind: "mark", category: $("reason").value, text: $("note").value, better: $("better").value })
      .catch((err) => console.warn("comment not saved", err));
  }
};

// ------------------------------------------------------------------ comments
// Everything the daily analysis needs to judge a comment: the toy's state,
// its face, the conversation and diagnostics, and the last LLM exchanges.
function snapshot() {
  // JPEG keeps a 240×240 face near 15 KB, small enough to read back from D1.
  try { return canvas.toDataURL("image/jpeg", 0.85); } catch { return ""; }
}
function toyContext() {
  const status = M ? JSON.parse(takeString(M._toy_status())) : {};
  let llm = [];
  try { if (M) llm = JSON.parse(takeString(M._toy_llm_trace())); } catch (e) { llm = [{ error: String(e) }]; }
  return {
    state: {
      ...status,
      voiceMode,
      bandOverride: $("band").value,
      build: buildSha,
      userAgent: navigator.userAgent,
      speechRecognition: Boolean(Recognition),
      url: location.pathname + location.search,
      at: new Date().toISOString(),
    },
    log: trail.slice(),
    llm,
    screenshotNow: snapshot(),
  };
}
async function sendComment(fields) {
  const ctx = toyContext();
  const body = { ...fields, ...ctx, line: lastToyLine, source: ctx.state.lastSource || "", screenshot: lastToyShot };
  const r = await api("/api/comments", { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(body) });
  if (!r.ok) throw new Error("HTTP " + r.status);
  return (await r.json()).id;
}

$("commentOpen").onclick = () => {
  $("commentLine").textContent = lastToyLine ? "Last line: “" + lastToyLine + "”" : "";
  $("commentText").value = "";
  $("commentForm").hidden = false;
  $("commentText").focus();
};
$("commentCancel").onclick = () => { $("commentForm").hidden = true; };
$("commentForm").onsubmit = async (e) => {
  e.preventDefault();
  const text = $("commentText").value.trim();
  if (!text) return;
  $("commentForm").hidden = true;
  try {
    const id = await sendComment({ kind: "comment", category: $("commentTopic").value, text });
    $("hearing").textContent = "Comment #" + id + " saved with the toy's state, face, log and last LLM calls. Thank you!";
  } catch (err) {
    console.warn("comment not saved", err);
    $("hearing").textContent = "The comment could not be saved: " + err.message;
  }
};

const REASONS = { too_hard: "too hard", too_easy: "too easy", scary: "scary", rude: "rude", not_funny: "not funny",
  wrong_for_age: "wrong for the age", wrong_fact: "wrong fact", other: "other" };
async function loadMarks() {
  try {
    const list = await (await api("/api/marks")).json();
    const box = $("marks");
    box.replaceChildren();
    let count = 0;
    for (const m of list) {
      for (const line of m.text.split("\n")) {
        if (!line.startsWith("note=")) continue;
        const f = line.slice(5).split("|");
        if (f.length < 10) continue;
        const [day, child, reason, , band, active, source, said, note, better] = f;
        const div = document.createElement("div");
        const who = document.createElement("span");
        who.className = "who";
        who.textContent = m.user;
        div.append(who, ` · ${day} · ${REASONS[reason] || reason}${child ? " (" + child + ")" : " (family)"} · band ${band || "?"}${active === "1" ? "" : " · off"} · ${source}\n  “${said}”` +
          (note ? `\n  note: ${note}` : "") + (better ? `\n  better: “${better}”` : "") + "\n");
        box.append(div);
        count++;
      }
    }
    if (!count) box.textContent = "No marks yet. Use Mark next to the toy's latest line.";
  } catch (e) { $("marks").textContent = "Could not load marks."; }
}

// ------------------------------------------------------------------ start
async function main() {
  hearingNote();
  $("voice").value = voiceMode;
  $("voice").onchange = () => {
    voiceMode = $("voice").value;
    localStorage.setItem("toy.voice", voiceMode);
    applyVoiceMode();
    if (voiceMode !== "browser") hush();
  };
  const me = await (await api("/api/me")).json();
  $("who").textContent = "Signed in as " + me.user;
  buildSha = me.build || "";
  const blobs = await (await api("/api/storage")).json();

  if (!window.crossOriginIsolated) {
    $("caption").textContent = "This browser blocked the toy's threads (no cross-origin isolation). Try Chrome, Edge, Firefox or Safari 16+.";
  }
  M = await createToy({ locateFile: (f) => "/" + f });
  for (const [key, b64] of Object.entries(blobs)) {
    const bytes = b64ToBytes(b64);
    const p = M._malloc(bytes.length || 1);
    M.HEAPU8.set(bytes, p);
    withString(key, (k) => M._toy_preload(k, p, bytes.length));
    M._free(p);
  }
  // Russian first, as on the toy; "говори по-английски" / "speak English" switches.
  const startLang = new URLSearchParams(location.search).get("lang") === "en" ? "en" : "ru";
  const seed = (Math.random() * 0xffffffff) >>> 0;
  const llmOn = withString(startLang, (l) => withString(me.providers.join(","), (p) =>
    M._toy_start(l, DISPLAY.width, DISPLAY.height, DISPLAY.round, p, seed)));
  addLine("llm", llmOn ? "(LLM on: " + me.providers.join(", ") + ")" : "(offline: the script's own rules)");

  const talk = $("talk");
  talk.addEventListener("pointerdown", startTalk);
  talk.addEventListener("pointerup", endTalk);
  talk.addEventListener("pointerleave", endTalk);
  talk.addEventListener("pointercancel", endTalk);
  addEventListener("keydown", (e) => { if (e.code === "Space" && e.target === document.body && !e.repeat) startTalk(e); });
  addEventListener("keyup", (e) => { if (e.code === "Space" && e.target === document.body) endTalk(e); });
  $("typed").onsubmit = (e) => { e.preventDefault(); sayTyped($("words").value); $("words").value = ""; };
  $("stop").onclick = () => { hush(); M._toy_press(2); };
  let muted = false;
  $("mute").onclick = () => { muted = !muted; M._toy_press(muted ? 3 : 4); };
  $("restart").onclick = () => sayTyped(lang === "en" ? "start over" : "давай заново");
  // The language buttons ask the toy the way a child would; the brain saves it in the profile.
  $("langRu").onclick = () => { if (lang !== "ru") sayTyped("говори по-русски"); };
  $("langEn").onclick = () => { if (lang !== "en") sayTyped("speak English"); };
  $("band").onchange = () => withString($("band").value, (b) => M._toy_set_band(b));
  document.addEventListener("pointerdown", ensureAudio, { once: true });

  setInterval(() => { M._toy_tick(); pumpAudio(); handleEvents(); }, 10);
  statusTimer = setInterval(showStatus, 500);
  requestAnimationFrame(drawFrame);
  loadMarks();
  setInterval(loadMarks, 60000);
}

main().catch((e) => {
  console.error(e);
  $("caption").textContent = "The toy could not start: " + e.message;
});
