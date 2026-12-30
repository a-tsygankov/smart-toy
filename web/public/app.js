// The hosted simulator's side of the shared interface (sim-ui/, ADR 0010):
// draws the toy's screen, plays its sound, speaks its lines with the browser's
// voice or the toy's own Russian one, turns the reviewer's speech or typing into the child's words, and
// keeps the reviewer's toy memory on the server. The toy itself (core + brain)
// is toy-web.wasm.
import { h, PerfPanel, SimUi, SpeechTurn } from "./sim-ui/index.js";
import { Saver } from "./save.js";
import * as T from "./toy-ui.js";
import { CHOICE, GROUP, KNOW, SET, SHEET, STATE } from "./toy-hints.js";
import { statePanel } from "./toy-state.js";
import { scenarioLab } from "./scenario-lab.js";
import { watchUiVersion } from "./version-check.mjs";
import { loadChoice, request, saveChoice, shownChoice, testServer, withSavedKey } from "./own-llm.js";
import { ownLlmPanel } from "./own-llm-panel.js";
import { pickVoice as pickFrom, savedVoice, saveVoice, voiceChoices } from "./browser-voices.js";
import { TINY_VOICES, TinyVoice } from "./tiny-voice.js";
import { Greeting } from "./greeting.js";
import { OwnEars, OwnTurn, recordMic, savedListening, saveListening, wantsTiny } from "./own-ears.js";

const UI_VERSION = "0.24.0"; // the same as version.json
const RATE = 16000;
// The drawn face is as sharp as the place it is shown in.
const FACE = innerWidth >= 900 ? 480 : 240;
const DISPLAY = { width: FACE, height: FACE, round: 1 };

let M = null; // the WebAssembly module
const llmChoice = loadChoice(localStorage); // the online models or the reviewer's own server
let voiceMode = localStorage.getItem("toy.voice") || "toy";
let lang = "ru", band = "", muted = false, user = "", buildSha = "";
let parentChanged = false, updateReady = null;
// Every line of the conversation by id, so any of them can be marked. The
// toy's own lines carry the WebAssembly's id, which it keeps for the last 64.
const LINES_MAX = 300, SAID_MAX = 64;
const lines = new Map(); // id -> { id, n, role, text, source, band, at, shot }
let lastSaidId = 0, lineCount = 0;

// The last lines of conversation and diagnostics, sent with a reviewer's
// comment so the daily analysis sees what led up to it.
const TRAIL_MAX = 400;
const trail = [];
function remember(who, text, more) {
  trail.push({ t: new Date().toISOString(), who, text: String(text).slice(0, 2000), ...more });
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

// How the page's own parts are doing: hearing, the voice, saving. Goes with
// every comment, with the last few times each was used.
const KEEP_USES = 12;
const parts = {
  hearing: { uses: [], lastError: "" },
  voice: { uses: [], lastError: "" },
  storage: { lastSavedAt: "", failedAt: "", saves: 0, failures: 0, lastError: "" },
};
function used(part, entry) {
  part.uses.push(entry);
  if (part.uses.length > KEEP_USES) part.uses.shift();
  return entry;
}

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
// Writes go back to the server a moment after the toy saves (save.js).
const saver = new Saver({
  api,
  saved() { parts.storage.saves++; parts.storage.lastSavedAt = new Date().toISOString(); },
  failed(key, e) {
    parts.storage.failures++;
    parts.storage.failedAt = new Date().toISOString();
    parts.storage.lastError = key + ": " + e.message;
    console.warn("save failed", key, e);
  },
  changed() { parentChanged = true; showBanner(); },
  flushed(keys) { if (keys.includes("brain.feedback")) loadMarks(); showStatus(); },
});
addEventListener("pagehide", () => { if (saver.waiting.size) saver.flush(); });
try {
  new BroadcastChannel("smart-toy").onmessage = (e) => {
    if (e.data?.type === "settings-changed") saver.changedElsewhere(e.data.keys ?? []);
  };
} catch {}

// ------------------------------------------------------------------ sound
// The browser speaks: always, or where the toy's own voice does not. Then the
// toy's sound is only a babble for the mouth, and stays silent.
let ownLine = false; // the line now is in the toy's own voice
const browserSpeaks = () => voiceMode === "browser" || voiceMode === "toy";
const playsToy = () => voiceMode === "babble" || (voiceMode === "toy" && ownLine);
let audio = null, gain = null, playEnd = 0, sources = [], speakerStops = 0;
function ensureAudio() {
  if (audio) return;
  audio = new AudioContext();
  gain = audio.createGain();
  gain.connect(audio.destination);
  applyVoiceMode();
}
const greeting = new Greeting((text) => !!M && !!withString(text, (p) => M._toy_preview_voice(p)));
// A touch lets the page play sound only when the finger is up again.
function firstClick(e) {
  ensureAudio();
  if (audio.state === "suspended") audio.resume().catch(() => {});
  if (e.target.closest?.("input, textarea")) greeting.cancel(); else greeting.click();
}
function applyVoiceMode() {
  if (gain) gain.gain.value = playsToy() ? 1 : 0;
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

// ------------------------------------------------------------------ performance log
// What the toy costs this browser, how long its answers take and every request
// to a model (docs/protocols/perf-log-v1.md). A browser does not tell a page its
// processor load: the time the page's main thread is busy stands in for it.
const PERF_EVERY = 30000, PERF_SEND = 60000, PERF_MAX = 400;
const perf = { run: "", rows: [], at: 0, busy: 0, pictures: 0, last: 0, gap: 0, asking: false, memory: 0, sentAt: 0, sending: false, turn: null };
function perfAdd(row) {
  perf.rows.push({ ...row, run: perf.run });
  if (perf.rows.length > PERF_MAX) perf.rows.shift();
}
// Runs one of the page's jobs and counts the time it takes.
function timed(job) {
  const from = performance.now();
  try { job(); } finally { perf.busy += performance.now() - from; }
}
function perfStart(readyMs) {
  perf.run = "web-" + new Date().toISOString().replace(/[^0-9T]/g, "") + "-" + Math.random().toString(36).slice(2, 6);
  const system = [/Android|iPhone|iPad|Windows|Mac|Linux/.exec(navigator.userAgent)?.[0], /Edg|Firefox|Chrome|Safari/.exec(navigator.userAgent)?.[0].replace("Edg", "Edge")].filter(Boolean).join(" ");
  perfAdd({ t: "run", at: new Date().toISOString(), system, cores: navigator.hardwareConcurrency, readyMs: Math.round(readyMs) });
  perfClear();
}
function perfClear() { perf.at = perf.last = performance.now(); perf.busy = perf.pictures = perf.gap = 0; }
function perfTick(now) {
  // A hidden page is slowed down by the browser: that is no measure of the toy.
  if (document.hidden) return perfClear();
  perf.gap = Math.max(perf.gap, now - perf.last);
  perf.last = now;
  if (now - perf.at < PERF_EVERY) return;
  const row = { t: "use", at: new Date().toISOString(), seconds: Math.round((now - perf.at) / 100) / 10, busy: Math.round(perf.busy / (now - perf.at) * 1000) / 10,
    memory: Math.round(Math.max(perf.memory, M.HEAPU8.length / 1048576)), pictures: Math.round(perf.pictures * 10000 / (now - perf.at)) / 10, gap: Math.round(perf.gap) };
  perfAdd(row);
  perfClear();
  // Chrome and Edge count the page's memory when they next tidy it, with the
  // toy's threads; elsewhere only the toy's own memory is known.
  if (performance.measureUserAgentSpecificMemory && !perf.asking) {
    perf.asking = true;
    performance.measureUserAgentSpecificMemory().then((m) => { perf.memory = m.bytes / 1048576; }, () => {}).finally(() => { perf.asking = false; });
  }
  if (now - perf.sentAt > PERF_SEND) void perfSend();
}
async function perfSend() {
  if (perf.sending || !perf.rows.length) return;
  perf.sending = true;
  perf.sentAt = performance.now();
  const rows = perf.rows.splice(0);
  try {
    const r = await fetch("/api/perf", { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(rows), keepalive: document.hidden });
    if (!r.ok && r.status !== 400 && r.status !== 413) throw new Error("HTTP " + r.status);
  } catch { perf.rows.unshift(...rows); if (perf.rows.length > PERF_MAX) perf.rows.splice(0, perf.rows.length - PERF_MAX); }
  perf.sending = false;
}
document.addEventListener("visibilitychange", () => { if (document.hidden) void perfSend(); });
// A turn or a request, as the toy tells it. The page adds what only it knows:
// how long the browser took to recognise the speech and to begin to speak.
function perfRow(row) {
  if (row.t === "turn") {
    const heard = parts.hearing.uses.at(-1), use = parts.voice.uses.at(-1);
    delete row.hear;
    if (heard?.input === "speech" && heard.recogniseMs >= 0) { row.hear = heard.recogniseMs; row.total += heard.recogniseMs; }
    row.hearing = heard?.input === "typed" ? "typed" : row.hearing;
    if (voiceMode === "toy" && use?.own) row.voice = use.voice; // the toy waited for it: make is right
    else if (browserSpeaks() && use) {
      row.voice = use.voice || "browser";
      delete row.make;
      perfAdd(row);
      perf.turn = { use, row: perf.rows.at(-1) };
      if (use.startMs >= 0) voiceStarted(use);
      return;
    }
    else row.voice = voiceMode === "babble" ? "babble" : "captions";
  }
  perfAdd(row);
}
function voiceStarted(use) {
  if (perf.turn?.use !== use) return;
  perf.turn.row.make = use.startMs;
  perf.turn.row.total += use.startMs;
  perf.turn = null;
}

// The browser's own voice says the toy's lines.
let voices = [];
const chosenVoice = { ru: savedVoice(localStorage, "ru"), en: savedVoice(localStorage, "en") };
function loadVoices() { voices = speechSynthesis.getVoices(); }
if ("speechSynthesis" in window) { loadVoices(); speechSynthesis.onvoiceschanged = loadVoices; }
const pickVoice = (l) => pickFrom(voices, l, chosenVoice[l]);
function sayLine(text, l) {
  ownLine = false;
  applyVoiceMode();
  if (!browserSpeaks() || !("speechSynthesis" in window) || !text) return;
  const u = new SpeechSynthesisUtterance(text);
  u.lang = l === "en" ? "en-US" : "ru-RU";
  const v = pickVoice(l);
  if (v) u.voice = v;
  u.pitch = 1.35; // a little cartoonish, like the simulator's +3 semitones
  u.rate = 1.0;
  const t0 = performance.now();
  const use = used(parts.voice, { at: new Date().toISOString(), voice: v ? v.name : "", chars: text.length, startMs: -1, ms: -1, error: "" });
  u.onstart = () => { use.startMs = Math.round(performance.now() - t0); voiceStarted(use); };
  u.onend = () => { use.ms = Math.round(performance.now() - t0); };
  u.onerror = (e) => { use.error = e.error || "error"; if (e.error !== "canceled" && e.error !== "interrupted") parts.voice.lastError = e.error; };
  speechSynthesis.speak(u);
}
function hush() { saying++; if ("speechSynthesis" in window) speechSynthesis.cancel(); }

// The toy's own Russian voice, made in this page (tts-ru/). The toy waits for
// its samples and moves the mouth with them. While it loads, when it fails and
// for English the browser's voice speaks.
let tinyName = localStorage.getItem("toy.voice.tiny") || TINY_VOICES[0], saying = 0;
const tiny = new TinyVoice(() => new Worker("/tts-ru/worker.js", { type: "module" }), () => {
  handVoice();
  if (tiny.state === "failed") console.warn("the toy's own voice:", tiny.error);
  showStatus();
});
// Only a toy that speaks Russian needs the download.
function loadOwnVoice() { if (voiceMode === "toy" && lang === "ru" && tiny.state === "off") tiny.load(); }
function handVoice() { M?._toy_hand_voice?.(voiceMode === "toy" && tiny.state === "ready" ? 1 : 0); }
async function sayOwn(e) {
  const mine = ++saying;
  const use = used(parts.voice, { at: new Date().toISOString(), voice: "Toy voice " + tinyName, own: true, chars: e.a.length, startMs: -1, ms: -1, error: "" });
  if (!audio) greeting.unheard(e.a);
  const said = await tiny.say(e.a, tinyName);
  if (!said) {
    use.error = tiny.error || "no answer";
    M._toy_voice_ready(e.line, 0, -1);
    if (mine === saying) sayLine(e.c || e.a, e.b);
    return;
  }
  use.startMs = said.ms;
  use.ms = Math.round((said.pcm.length / RATE) * 1000);
  if (mine === saying) { ownLine = true; applyVoiceMode(); }
  const p = M._malloc(said.pcm.length * 2);
  M.HEAP16.set(said.pcm, p >> 1);
  M._toy_voice_ready(e.line, p, said.pcm.length);
  M._free(p);
}

// ------------------------------------------------------------------ screen
const canvas = document.createElement("canvas");
canvas.width = canvas.height = FACE;
canvas.className = "toy-canvas";
const ctx = canvas.getContext("2d");
let character = ToyCharacters.load(localStorage), characterState = {};
const reducedMotion = matchMedia("(prefers-reduced-motion: reduce)");
const threeIds=["trumbo"];
const FLAT = [["bubo","Bubo · 3D"],["plush", "Original plush"], ["robot", "Pip · robot"]];
const pip = new PipRobot();
const pref=(key, fallback)=>{try{return localStorage.getItem("toy.3d."+key)??fallback}catch{return fallback}};
const persist=(key,value)=>{try{localStorage.setItem("toy.3d."+key,value)}catch{}};
// "coat", not the older "material": everyone starts on long fur once.
const coat = pref("coat", "1");
const look = {
  material: ["0","1","2","4","6"].includes(coat) ? Number(coat) : 1,
  quality: pref("quality","0") === "1" ? 1 : 0, drawing: pref("drawing","0") === "1" ? 1 : 0,
  rotation: Number(pref("rotation","18")) || 0, autoRotate: pref("autoRotate","false") === "true",
  movement: 0, preview: 0, // these two start afresh with every visit
};
function setLook(id, value) {
  look[id] = id === "autoRotate" ? Boolean(value) : Number(value);
  if (id === "movement" || id === "preview") previewEpoch = performance.now();
  else persist(id === "material" ? "coat" : id, look[id]);
  if (id === "drawing") { furFailures = 0; furRetryAt = 0; fur?.pace.reset(); }
}
function showCharacter() {
  const name = [...T.LOOKS.character, ...FLAT].find(([id]) => id === character)?.[1] ?? character;
  canvas.setAttribute("aria-label", "Toy character: " + name);
  canvas.setAttribute("role", "img");
  canvas.classList.toggle("round", character === "plush");
}
let lastDraw=-100,previewEpoch=performance.now(),renderRetryAt=0;
const companionAngle=now=>look.rotation*Math.PI/180+(look.autoRotate&&!reducedMotion.matches?now*.00035:0);
const companionTime=now=>(look.movement||look.preview?Math.max(0,now-previewEpoch):now)/1000;

// Trumbo's layered fur on the graphics chip. Without one, after errors, or when
// it is too slow here, the processor draws him as before.
let bubo=null, trumbo=null;
// What the toy does this moment, for the characters this page moves itself.
const liveState=()=>({...JSON.parse(takeString(M._toy_status())),listening:ui.talk.listening,speaking:speaking()});
let fur=null,furFailures=0,furRetryAt=0,furShown=false;
function drawFur(now) {
  const material=look.material;
  if(!["trumbo","bubo"].includes(character)||look.drawing||furFailures>2||now<furRetryAt)return false;
  if(character==="trumbo"&&(!TrumboFur.has(material)||!M._toy_trumbo_pose))return false;
  try {
    fur=character==="bubo"?(bubo??=new BuboFur()):(trumbo??=new TrumboFur(M));
    const picture=fur.draw({material,quality:look.quality,time:companionTime(now),rotation:companionAngle(now),reduced:reducedMotion.matches,preview:look.preview,movement:look.movement},now,character==="bubo"?liveState():characterState);
    if(fur.pace.lost){furFailures=9;console.warn("Fur: too slow on this device's graphics chip");return false}
    if(canvas.width!==picture.width||canvas.height!==picture.height){canvas.width=picture.width;canvas.height=picture.height}
    ctx.drawImage(picture,0,0);
    return true;
  } catch(error) {
    ++furFailures;furRetryAt=now+2000;if(character==="bubo")bubo=null;else trumbo=null;fur=null;
    console.warn("Fur:",error);
    return false;
  }
}
// How he is drawn, for the settings.
function drawingText() {
  if (character === "bubo") return furShown ? `Graphics chip, ${fur.pace.fps || "…"} pictures a second` : "Processor · Bubo illustration";
  if (character !== "trumbo") return "Processor";
  if (furShown) return `Graphics chip, ${fur.pace.fps || "…"} pictures a second`;
  return look.drawing || !TrumboFur.has(look.material) ? "Processor" : "Processor (the graphics chip cannot draw his fur here)";
}

// A short touch is a tap; on Trumbo's ear, that ear answers too. A drag over
// his fur strokes it, a drag beside him turns him.
const pointOn=event=>{const box=canvas.getBoundingClientRect();return[(event.clientX-box.left)/box.width,(event.clientY-box.top)/box.height]};
function tap(x,y,hit) {
  if(!M?._toy_press)return;
  M._toy_press(7);
  if(character!=="trumbo"||!M._toy_companion_touch)return;
  const now=performance.now();
  let side=0;
  if(furShown)side=fur.ear(hit);
  else if(Math.abs(x-.5)>.17&&y<.55)side=Math.sign(x-.5)*(Math.cos(companionAngle(now))<0?-1:1);
  if(side)M._toy_companion_touch(side,companionTime(now));
}
let drag=null;
canvas.addEventListener("pointerdown",event=>{
  if(!event.isPrimary||event.button)return;
  const [x,y]=pointOn(event);
  drag={id:event.pointerId,x,y,startX:event.clientX,startY:event.clientY,moved:false,angle:look.rotation,hit:furShown?fur.pick(x,y):null};
  drag.turns=furShown&&!drag.hit;
  if(furShown)canvas.setPointerCapture(event.pointerId);
});
canvas.addEventListener("pointermove",event=>{
  if(drag?.id!==event.pointerId)return;
  drag.moved||=Math.hypot(event.clientX-drag.startX,event.clientY-drag.startY)>8;
  if(!drag.moved||!furShown)return;
  const [x,y]=pointOn(event);
  if(drag.turns){
    const angle=drag.angle+(x-drag.x)*280;
    setLook("rotation",Math.round(((angle+180)%360+360)%360-180));
  } else {
    const hit=fur.pick(x,y);
    if(!hit)return;
    if(drag.hit&&!fur.stroke(drag.hit,hit,performance.now()))return;
    drag.hit=hit;
  }
});
canvas.addEventListener("pointerup",event=>{
  if(drag?.id!==event.pointerId)return;
  if(!drag.moved)tap(drag.x,drag.y,drag.hit);
  drag=null;
});
canvas.addEventListener("pointercancel",()=>{drag=null});
const nextFrame = (now) => timed(() => drawFrame(now));
function drawFrame(now=performance.now()) {
  requestAnimationFrame(nextFrame);
  if(document.hidden){fur?.pace.pause();return}
  if(now-lastDraw<32)return;
  lastDraw=now;
  perf.pictures++;
  furShown=drawFur(now);
  if(furShown)return;
  if(character==="bubo"){const w=look.quality?480:360;if(canvas.width!==w||canvas.height!==w)canvas.width=canvas.height=w;BuboFur.fallback(ctx,w,w,{time:companionTime(now),preview:look.preview,movement:look.movement,reduced:reducedMotion.matches},liveState());return;}
  if(character==="robot"){
    const w=look.quality?960:640;
    if(canvas.width!==w||canvas.height!==w)canvas.width=canvas.height=w;
    pip.draw(ctx,w,{time:companionTime(now),preview:look.preview,movement:look.movement,reduced:reducedMotion.matches},now,liveState());
    return;
  }
  if(threeIds.includes(character)&&M._toy_companion_mesh&&now>=renderRetryAt){
    try {
    const w=look.quality?480:360,h=w;
    if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
    const ptr=M._toy_companion_mesh(threeIds.indexOf(character),look.material,look.quality,companionTime(now),companionAngle(now),reducedMotion.matches?1:0,look.preview,look.movement);
    const data=new Uint8ClampedArray(M.HEAPU8.buffer,ptr,w*h*4).slice();
    ctx.putImageData(new ImageData(data,w,h),0,0);
    return;
    } catch(error) {
      renderRetryAt=now+2000;
      console.warn("Companion renderer:",error);
    }
  }
  const ptr = M._toy_frame();
  if (ptr) {
    const w = M._toy_frame_width(), h = M._toy_frame_height();
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    const img = new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, ptr, w * h * 4).slice(), w, h);
    ctx.putImageData(img, 0, 0);
  }
}

// ------------------------------------------------------------------ conversation
// Is it speaking now: with the browser's voice, its own or its babble.
const speaking = () => (browserSpeaks() && !!window.speechSynthesis?.speaking) || (playsToy() && !!audio && playEnd > audio.currentTime);

function addLine(who, text, ev = {}) {
  if (who === "llm" && !/^intent=|^\(offline|^\(concern|^\(LLM/.test(text)) return; // keep the provider chatter out
  const role = who === "toy" ? "device" : who === "child" ? "person" : "note";
  const entry = { id: ev.id || who + "-" + ++lineCount, n: ++lineCount, role, text, source: ev.source || (role === "device" ? "" : who), band: ev.band || "", at: new Date().toISOString(), shot: "" };
  lines.set(String(entry.id), entry);
  if (lines.size > LINES_MAX) lines.delete(lines.keys().next().value);
  if (role === "device") {
    lastSaidId = entry.id;
    // The face a moment after the line starts, when the mood has settled.
    setTimeout(() => { if (lastSaidId === entry.id) entry.shot = snapshot(); }, 250);
    const said = [...lines.values()].filter((l) => l.role === "device");
    if (said.length > SAID_MAX) said[said.length - SAID_MAX - 1].shot = "";
  }
  ui.addLine({ id: String(entry.id), role, who: T.WHO[role], text });
  return entry;
}

function handleEvents() {
  const events = JSON.parse(takeString(M._toy_take_events()));
  for (const e of events) {
    if (e.type === "perf") perfRow(e.row);
    else if (e.type === "log") {
      const line = addLine(e.a, e.b, e);
      remember(e.a, e.b, line && { id: line.id, source: line.source });
    }
    else if (e.type === "scenario") { if (e.event.ev === "models") modelsAsked?.(e.event); else panel.event(e.event); }
    else if (e.type === "say") { ui.setCaption(e.a); lang = e.b || lang; if (e.line) sayOwn(e); else { saying++; sayLine(e.c || e.a, e.b); } }
    else if (e.type === "hush") { remember("toy", "(hush)"); hush(); }
    else if (e.type === "store") saver.queue(e.a, b64ToBytes(e.b));
    else if (e.type === "remove") saver.queue(e.a, null);
  }
}

// ------------------------------------------------------------------ indicators
// Does an LLM answer? A check asks for the providers' model lists, which uses
// no quota; real turns update it too.
let llmHealth = { state: "unchecked", providers: [] }, llmAskedAt = 0, lastTurn = null, online = null;
function checkLlm() {
  if (!M) return;
  llmAskedAt = performance.now();
  M._toy_llm_check();
}
const clock = (iso) => (iso ? new Date(iso).toLocaleTimeString() : "");
function showStatus() {
  if (!M) return;
  llmHealth = JSON.parse(takeString(M._toy_llm_health()));
  llmPanel.refresh();
  const every = llmHealth.state === "offline" ? 60000 : 300000;
  if (llmHealth.state !== "none" && !document.hidden && performance.now() - llmAskedAt > every) checkLlm();
  const s = JSON.parse(takeString(M._toy_status()));
  if (s.turns !== characterState.turns || !lastTurn) lastTurn = JSON.parse(takeString(M._toy_details())).turns?.at(-1) ?? null;
  characterState = s;
  lang = s.lang || lang;
  loadOwnVoice();
  // The browser's voice outlives the core's own sound.
  const mode = ui.talk.listening ? "listening" : speaking() ? "speaking" : String(s.mode).toLowerCase();
  ui.setMode(mode);
  const own = ownVoiceNow(), voice = own ? null : pickVoice(lang), heard = parts.hearing.uses.at(-1), denied = micPermission === "denied";
  ui.setHealth(T.healthItems({
    mode, mood: s.mood, muted, llm: llmHealth, llmChange: true, llmTurn: T.turnText(lastTurn),
    stateDetails: ["Step: " + s.step, "Turns: " + s.turns, "Age band: " + s.band],
    mic: { listening: ui.talk.listening, available: listening === "tiny" ? ears.state !== "failed" : Boolean(Recognition),
      problem: listening === "tiny" && ears.state === "failed" ? "TinyASR is not working. " + ears.error : denied ? "The browser may not use the microphone: allow it in the site settings." : heard?.error && heard.error !== "no-speech" ? "Last try: " + heard.error : "",
      details: listening === "tiny" ? [ears.state === "ready" ? "TinyASR listens in this page: the sound stays on this device." : earsText(), ...(heard ? [`Last turn: ${heard.input}, ${heard.chars} letters`] : [])]
        : Recognition ? ["Your browser's speech recognition does the listening.", heard ? `Last turn: ${heard.input}, ${heard.chars} letters` : "Not used yet"] : ["This browser has no speech recognition: type instead."] },
    voice: { off: voiceMode === "none", speaking: speaking(), name: own ? "Toy voice " + tinyName : voiceMode === "babble" ? "Toy babble" : voice?.name.replace(/^(Microsoft|Google) /, "").replace(/ Online.*| - .*/, ""),
      problem: voiceMode === "toy" && tiny.state === "failed" ? "The toy's own voice did not start, so the browser's voice speaks. " + tiny.error
        : browserSpeaks() && !own ? (voice ? parts.voice.lastError && "Last error: " + parts.voice.lastError : "This browser has no voice for this language.") : "",
      details: own ? ["Made in this page (tiny-voca-ru)"] : browserSpeaks() && voice ? [voice.name + " (" + voice.lang + ")"] : [] },
    saving: { waiting: saver.waiting.size > 0, failed: saveFailing(), details: [parts.storage.lastSavedAt ? "Last saved at " + clock(parts.storage.lastSavedAt) : "Nothing new to save yet", ...(saveFailing() ? [parts.storage.lastError] : [])] },
  }));
  showSettings(s);
  showKnown(s);
}
const ownVoiceNow = () => voiceMode === "toy" && lang === "ru" && tiny.state === "ready";
const saveFailing = () => parts.storage.failedAt > parts.storage.lastSavedAt;

// ------------------------------------------------------------------ settings
function showSettings(s) {
  const three = threeIds.includes(character)||character==="bubo";
  ui.setSettings([
    { id: "talk", title: "Voice and language", hint: GROUP.talk, open: true, items: [
      { id: "lang", label: "Language", kind: "select", value: lang, options: T.choices(T.LOOKS.lang), hint: SET.lang },
      { id: "voice", label: "Voice", kind: "select", value: voiceMode, hint: SET.webVoice,
        options: T.choices([["browser", "Browser voice"], ["toy", "Toy voice (Russian)"], ["babble", "Toy babble"], ["none", "Captions only"]], CHOICE.webVoice) },
      ...(voiceMode === "toy" && lang === "ru" ? [{ id: "toyVoice", label: "Toy voice", kind: "select", value: tinyName, hint: SET.toyVoice, options: T.choices(TINY_VOICES.map((v) => [v, v])) }] : []),
      ...(voiceMode === "toy" && lang === "ru" && tiny.state !== "ready" ? [{ id: "toyVoiceState", label: "Toy voice is", kind: "info", hint: SET.toyVoiceState,
        value: tiny.state === "failed" ? "not working" : `loading, ${tiny.percent}%` }] : []),
      ...((voiceMode === "browser" || (voiceMode === "toy" && lang === "en")) && "speechSynthesis" in window ? [{ id: "browserVoice", label: "Browser voice", kind: "select", value: chosenVoice[lang],
        hint: SET.browserVoice, options: T.choices(voiceChoices(voices, lang, chosenVoice[lang])) }] : []),
      { id: "listening", label: "Listening", kind: "select", value: listening, hint: SET.listening,
        options: T.choices([...(Recognition ? [["browser", "Browser"]] : []), ["tiny", "TinyASR (on this device)"]], CHOICE.listening) },
      ...(listening === "tiny" && ears.state !== "ready" ? [{ id: "listeningState", label: "TinyASR is", kind: "info", hint: SET.listeningState, value: ears.state === "failed" ? "not working" : ears.state === "off" ? "loads at the first press" : `loading, ${ears.percent}%` }] : []),
      { id: "tryVoice", label: "Hear the voice", kind: "button", hint: SET.tryVoice, disabled: !browserSpeaks() },
    ] },
    { id: "looks", title: "Looks", hint: GROUP.looks, open: true, items: [
      ...T.looksItems({ character, ...(three ? { material: String(look.material), ...(["trumbo","bubo"].includes(character) ? { drawing: String(look.drawing) } : {}), rotation: look.rotation, autoRotate: look.autoRotate } : {}), ...(three || character === "robot" ? { quality: String(look.quality), movement: String(look.movement), preview: String(look.preview) } : {}) }, FLAT),
      { id: "drawingInfo", label: "Drawn by", kind: "info", value: drawingText(), hint: SET.drawnBy },
    ] },
    { id: "model", title: "Language model", hint: GROUP.model, items: T.modelItems(llmChoice.use === "own", "Online models") },
    { id: "child", title: "The child", hint: GROUP.child, items: [
      { id: "band", label: "Age band", kind: "select", value: band, options: T.bandChoices(), hint: SET.band },
      { id: "bandNow", label: "In use now", kind: "info", value: s.band, hint: SET.bandNow },
    ] },
    { id: "account", title: "Account", hint: GROUP.account, items: [
      { id: "user", label: "Signed in as", kind: "info", value: user, hint: SET.user },
      { id: "parent", label: "Page for grown-ups", kind: "link", href: "/parent/", hint: SET.parent },
      { id: "logout", label: "Sign out", kind: "link", href: "/logout", hint: SET.logout },
    ] },
  ]);
}
function onSetting(id, value) {
  if (id in look) setLook(id, value);
  else if (id === "character") { character = ToyCharacters.save(localStorage, value); furShown=false;furFailures=0;furRetryAt=0;fur=null;drag=null;if(character==="bubo"){try{if(!localStorage.getItem("toy.bubo.initialized")){setLook("material","1");setLook("drawing","0");localStorage.setItem("toy.bubo.initialized","1");}}catch{look.material=1;look.drawing=0;}}showCharacter(); }
  else if (id === "voice") {
    voiceMode = value;
    localStorage.setItem("toy.voice", voiceMode);
    hush();
    if (voiceMode !== "toy") tiny.stop();
    else if (tiny.state === "failed") tiny.load();
    else loadOwnVoice();
    handVoice();
    applyVoiceMode();
  }
  else if (id === "listening") {
    listening = value;
    saveListening(localStorage, value);
    if (ui.talk.listening) ui.talk.abort();
    if (value === "tiny") ears.load(); else ears.stop();
  }
  else if (id === "toyVoice") { tinyName = value; localStorage.setItem("toy.voice.tiny", value); }
  else if (id === "browserVoice") { chosenVoice[lang] = value; saveVoice(localStorage, lang, value); hush(); }
  else if (id === "llmChange") llmPanel.open();
  else if (id === "tryVoice") {
    const line = lang === "en" ? "Hello! This is how I sound." : "Привет! Вот так я говорю.";
    hush();
    if (voiceMode === "toy" && tiny.state === "failed") tiny.load();
    // Through the toy, so that the mouth moves with it.
    if (!ownVoiceNow()) sayLine(line, lang);
    else if (!withString(line, (p) => M._toy_preview_voice(p))) ui.toast("The toy is busy: try again in a moment.");
  }
  else if (id === "band") { band = value; withString(band, (b) => M._toy_set_band(b)); }
  // The toy is asked the way a child would ask; the brain saves it in the profile.
  else if (id === "lang" && value !== lang) sayTyped(value === "en" ? "speak English" : "говори по-русски");
  showStatus();
}

// The sheet with what the toy knows, and every reviewer's marks.
const toyFile = statePanel({
  live: true,
  async ask(request) {
    if (!M) return { ok: false, text: "The toy is still loading." };
    // The toy here holds an older copy than the server.
    if (parentChanged) return { ok: false, text: "The toy's memory was changed on another page or device. Reload the toy first." };
    return JSON.parse(withString(JSON.stringify(request), (p) => takeString(M._toy_state(p))));
  },
  changed() { hush(); band = JSON.parse(takeString(M._toy_details())).profile?.bandOverride || ""; showStatus(); },
});
const known = document.createElement("dl"), marks = document.createElement("div"), memory = document.createElement("div");
known.className = "known";
marks.className = "marks";
marks.textContent = "Loading…";
{
  const title = (text, hint) => h("h3", {}, h("span", { hint }, text));
  memory.append(title("About the child", KNOW.about), known, title("In numbers", STATE.stats), toyFile.stats, title("The toy as a file", STATE.title), toyFile.node, title("Marks from all reviewers", KNOW.marks), marks);
}
function showKnown(s) {
  const rows = [["Child", s.child], ["Toy's name", s.toy], ["Age", s.age], ["Colour", s.colour], ["Animal", s.animal], ["Memories", s.memories], ["Age band", s.band], ["Language", s.lang], ["Your marks", s.marks]];
  const now = JSON.stringify(rows);
  if (known.dataset.shown === now) return;
  known.dataset.shown = now;
  known.replaceChildren(...rows.flatMap(([k, v]) => {
    return [h("dt", {}, h("span", { hint: KNOW[k] }, k)), h("dd", {}, String(v || "–"))];
  }));
}

// ------------------------------------------------------------------ talking
const Recognition = window.SpeechRecognition || window.webkitSpeechRecognition;
const IOS = /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
let speech = null, ending = null, hearingUse = null, talkAt = 0, talkCount = 0;
let listening = savedListening(localStorage, Boolean(Recognition));
const ears = new OwnEars(() => new Worker("/listen/worker.js", { type: "module" }), () => {
  if (ears.state === "failed") console.warn("TinyASR:", ears.error);
  if (M) showStatus();
});
const earsText = () => ears.state === "failed" ? "TinyASR is not working: type what the child says, or press again to try once more." : ears.state === "off" ? "TinyASR loads when you first press the talk button (about 36 MB). Typing works without it." : `TinyASR is loading, ${ears.percent}%. Type meanwhile, or wait a little.`;
const talk = {
  begin() {
    ensureAudio();
    greeting.cancel();
    hush();
    M?._toy_press(0); // squeeze down
    talkAt = performance.now();
    ++talkCount;
    const tiny = listening === "tiny", can = tiny ? ears.state === "ready" : Boolean(Recognition);
    hearingUse = used(parts.hearing, { at: new Date().toISOString(), input: !can ? "none" : tiny ? "tinyasr" : "speech", lang, holdMs: 0, recogniseMs: -1, chars: 0, confidence: -1, restarts: 0, error: "" });
    if (muted) ui.toast("The microphone is off. Press Mute to switch it on, or type.", "bad");
    else if (tiny && !can) {
      const broken = ears.state === "failed" ? earsText() : "";
      if (ears.state === "off") saveListening(localStorage, "tiny"); // wanted: next time with the page
      ears.load();
      ui.toast(broken || earsText(), "bad");
    }
    else if (!can) ui.toast("This browser has no speech recognition: type what the child says.", "bad");
    if (muted || !can) return;
    const use = hearingUse;
    const onError = (error) => {
      use.error = parts.hearing.lastError = error;
      remember("speech.error", error);
      if (error !== "no-speech") ui.toast(error === "not-allowed" || error === "service-not-allowed"
        ? "The browser blocked the microphone. Allow it in the site settings, or type." : "Speech recognition: " + error + ". You can type instead.", "bad");
    };
    speech = tiny ? new OwnTurn({ ears, lang: lang === "en" ? "en" : "ru", record: () => recordMic(audio), onError }) : new SpeechTurn({
      create: () => new Recognition(),
      lang: lang === "en" ? "en-US" : "ru-RU",
      lastWordsMs: IOS ? 2500 : 1500,
      onWords(words) { ui.talk.heard(); ui.setCaption("“" + words + "…”"); },
      onError,
    });
    showStatus();
  },
  async end() {
    const turn = speech, use = hearingUse, asked = performance.now(), count = talkCount;
    speech = null;
    ending = turn; // Stop can still reach it
    use.holdMs = Math.round(asked - talkAt);
    const words = turn ? await turn.stop() : "";
    if (ending === turn) ending = null;
    use.recogniseMs = Math.round(performance.now() - asked);
    use.chars = words.length;
    if (turn) { use.confidence = turn.confidence; use.restarts = turn.restarts; }
    if (!M || count !== talkCount) return; // Stop was pressed meanwhile
    withString(words, (p) => M._toy_child_says(p, 0));
    M._toy_press(1); // squeeze up: the turn goes to the brain
  },
  cancel() {
    ++talkCount;
    speech?.cancel();
    ending?.cancel();
    speech = ending = null;
    M?._toy_press(2);
  },
};

function sayTyped(text) {
  if (!M) return;
  ensureAudio();
  greeting.cancel();
  hush();
  used(parts.hearing, { at: new Date().toISOString(), input: "typed", lang, chars: text.length });
  withString(text, (p) => M._toy_child_says(p, 1));
}

// ------------------------------------------------------------------ marks
// Everything the daily analysis needs to judge a comment: the toy's state,
// its face, the conversation and diagnostics, and the last LLM exchanges.
function snapshot() {
  // JPEG keeps a 240×240 face near 15 KB, small enough to read back from D1.
  try {
    if (canvas.width <= 480) return canvas.toDataURL("image/jpeg", 0.85);
    const small = document.createElement("canvas");
    small.width = 480; small.height = Math.round(480 * canvas.height / canvas.width);
    small.getContext("2d").drawImage(canvas, 0, 0, small.width, small.height);
    return small.toDataURL("image/jpeg", 0.85);
  } catch { return ""; }
}
function toyContext() {
  const status = M ? JSON.parse(takeString(M._toy_status())) : {};
  const read = (f) => { try { return M ? JSON.parse(takeString(M[f]())) : {}; } catch (e) { return { error: String(e) }; } };
  const llm = read("_toy_llm_trace"), details = read("_toy_details");
  const voice = pickVoice(lang);
  return {
    state: {
      origin: "web",
      ...status,
      settings: {
        llm: llmChoice.use, voiceMode, bandOverride: band, lang, character, muted, ...look, ui: UI_VERSION,
      },
      profile: details.profile,
      turns: details.turns,
      health: {
        llm: read("_toy_llm_health"),
        hearing: { engine: listening, own: { state: ears.state, error: ears.error }, supported: Boolean(Recognition), microphone: micPermission, ...parts.hearing },
        voice: {
          mode: voiceMode, own: { state: tiny.state, voice: tinyName, error: tiny.error }, supported: "speechSynthesis" in window, chosen: voice ? voice.name + " (" + voice.lang + ")" : "",
          voices: voices.length, audio: audio ? audio.state : "not started", ...parts.voice,
        },
        storage: { ...parts.storage, waiting: saver.waiting.size, parentChanged: saver.stale.size > 0 },
        toy: details.toy,
        page: {
          online: navigator.onLine, upSeconds: Math.round(performance.now() / 1000), threads: Boolean(window.crossOriginIsolated),
          drawing: furShown ? `graphics chip, ${fur.pace.fps} fps, step ${fur.pace.step}` : "processor",
          screen: innerWidth + "x" + innerHeight,
          errors: trail.filter((e) => e.who === "page.error" || e.who === "console.error").length,
        },
      },
      build: buildSha,
      userAgent: navigator.userAgent,
      url: location.pathname + location.search,
      at: new Date().toISOString(),
    },
    llm,
    screenshotNow: snapshot(),
  };
}
// Which line, said how many of the toy's lines ago, for the analysis.
const linesAgo = (entry) => [...lines.values()].filter((l) => l.role === "device" && l.n > entry.n).length;
// draft: from the shared form; its line is any line of the conversation, or none.
async function onMark(draft) {
  const kind = T.markKind(draft), target = draft.line ? lines.get(draft.line.id) : null;
  let note = "";
  if (kind === "mark") {
    // The toy itself learns from a reason on one of its recent lines.
    note = withString(draft.topic, (r) => withString(draft.note, (n) => withString(draft.better, (b) =>
      takeString(M._toy_mark_line(Number(target?.id) || 0xffffffff, r, n, b)))));
    if (note.startsWith("Marked")) remember("mark", note);
  }
  const ctx = toyContext();
  ctx.state.markedAt = draft.at; // when Mark was pressed: a draft can be sent much later
  ctx.state.about = target
    ? { line: target.id, role: target.role, lineAt: target.at, band: target.band, linesAgo: linesAgo(target), latest: target.id === lastSaidId }
    : draft.line ? { line: draft.line.id, role: draft.line.role } : "general";
  ctx.log = ToyDiagnostics.sectionOf(trail, target ? target.id : 0);
  ctx.state.sizes = { log: JSON.stringify(ctx.log).length, llm: JSON.stringify(ctx.llm).length };
  const body = JSON.stringify({ kind, category: draft.topic, text: draft.note, better: draft.better, ...ctx,
    line: draft.line?.text ?? "", source: target?.source ?? "", screenshot: target?.shot ?? "", screenshotWindow: draft.windowShot });
  const send = async () => {
    const r = await api("/api/comments", { method: "POST", headers: { "content-type": "application/json" }, body });
    if (!r.ok) throw new Error("HTTP " + r.status);
    return (await r.json()).id;
  };
  let id;
  try { id = await send(); } catch { await new Promise((ok) => setTimeout(ok, 2000)); id = await send(); }
  return `Saved as #${id}. ` + (note.startsWith("Marked") ? note : kind === "mark" ? "The toy no longer remembers this line, so only the reviewers see it." : "Thank you!");
}

const REASONS = { too_hard: "too hard", too_easy: "too easy", scary: "scary", rude: "rude", not_funny: "not funny",
  wrong_for_age: "wrong for the age", wrong_fact: "wrong fact", other: "other" };
async function loadMarks() {
  try {
    const list = await (await api("/api/marks")).json();
    const box = marks;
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
    if (!count) box.textContent = "No marks yet. Use the flag beside any of the toy's lines.";
  } catch (e) { marks.textContent = "Could not load marks."; }
}

// Whether the browser may use the microphone, where it tells.
let micPermission = "unknown";
navigator.permissions?.query({ name: "microphone" }).then((p) => {
  micPermission = p.state;
  p.onchange = () => { micPermission = p.state; };
}).catch(() => {});

// ------------------------------------------------------------------ conversations played to models
// The toy's WebAssembly plays them on a thread of its own, with a brain and a
// memory of their own; the records go to the server, for every reviewer to compare.
let modelsAsked = null; // the list comes later, as an event
async function runsApi(path = "", init) {
  const r = await api("/api/runs" + path, init);
  if (!r.ok) throw new Error((await r.json().catch(() => ({}))).error || "HTTP " + r.status);
  return r.json();
}
const deskSays = (error) => { if (error) throw new Error(error); };
const deskReady = () => { if (!M) throw new Error("The toy is still loading."); };
const { panel, sheet } = await scenarioLab({
  host: {
    models: () => new Promise((ok) => { deskReady(); modelsAsked = ok; deskSays(takeString(M._toy_scenario_models())); }),
    async start(plan) { deskReady(); deskSays(withString(JSON.stringify(plan), (p) => takeString(M._toy_scenario_start(p)))); },
    stop() { M?._toy_scenario_stop(); },
    async decide(choice) { deskReady(); deskSays(withString(JSON.stringify(choice), (p) => takeString(M._toy_scenario_decide(p)))); },
    look() { M?._toy_scenario_look(); },
    runs: () => runsApi(),
    run: (id) => runsApi("/" + encodeURIComponent(id)),
    async keep(record) { await runsApi("", { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(record) }); },
    async forget(id) { await runsApi("/" + encodeURIComponent(id), { method: "DELETE" }); },
  },
  conversation: () => ({ lang, lines: [...lines.values()].filter((l) => l.role === "person" && !l.text.startsWith("(")).map((l) => l.text.replace(/ \(sang\)$/, "")).slice(-60) }),
  ownHint: "Kept in this browser. The runs are saved on the server and every reviewer can read them: use no real child's name or details.",
});

const perfPanel = new PerfPanel({
  async rows(days) {
    await perfSend(); // this visit too
    const r = await api("/api/perf?days=" + days);
    if (!r.ok) throw new Error("HTTP " + r.status);
    return r.json();
  },
}, [
  "Every visit of every reviewer, while the page is in view: a sample each 30 seconds, sent about once a minute and kept 90 days. No words and no names are in the report.",
  "A browser does not tell a page its processor load. The share of time the page's main thread is busy stands in for it: the toy's thread for models, the browser's own drawing and the graphics chip are not in it.",
  "Memory is the page's own count in Chrome and Edge, and only the toy's part of it in other browsers.",
  "Recognition is timed from the release of the button to the words, the voice until the browser starts to speak. Both are the browser's services, unless TinyASR listens.",
  "Queries are the toy's own. Written conversations keep their own figures under Conversations.",
]);

// ------------------------------------------------------------------ start
const ui = new SimUi(document.body, {
  title: "Smart toy simulator", version: UI_VERSION, storageKey: "toy.ui", noteMax: T.NOTE_MAX,
  topics: T.TOPICS, textPlaceholder: T.TEXT_PLACEHOLDER, roleHints: T.ROLE_HINTS,
  help: T.help([{ title: "About this page", items: [
    ["Who it is for", "Grown-up reviewers only."],
    ["Speech", "Recognition uses your browser's service: Chrome and Edge send the audio to Google, Safari to Apple. With TinyASR, under Voice and language, the sound stays on this device. Typing works everywhere."],
    ["Language model", "Online models by default. Settings can switch the toy to a model server on your own network."],
    ["What is kept", "The toy's memory, per reviewer name, on the server. Audio is never stored."],
  ] }]),
  sheets: [{ id: "memory", title: "Memory and marks", hint: SHEET.memory, icon: "memory", content: memory, onOpen: () => toyFile.opened() }, sheet,
    { id: "perf", title: "Performance", hint: SHEET.perf, icon: "gauge", content: perfPanel.node, wide: true, onOpen: () => perfPanel.opened() }],
  talk,
  // iPhones deliver the last words late, and end a recognition on their own.
  timing: IOS ? { tailMinMs: 1200, quietMs: 1200, tailMaxMs: 4000 } : { tailMinMs: 500, quietMs: 800, tailMaxMs: 2500 },
  onText: sayTyped,
  onStop() { greeting.cancel(); hush(); M?._toy_press(2); },
  onMute(on) { greeting.cancel(); muted = on; if (on && ui.talk.listening) ui.talk.abort(); M?._toy_press(on ? 3 : 4); showStatus(); },
  onSetting, onMark,
  onHealthAction(id, action) { if (action === "change") llmPanel.open(); else if (id === "llm") { checkLlm(); ui.toast("Asking the models…"); } },
});
ui.stage.append(canvas);
// The toy meets its model when it starts, so a change needs a reload; what it remembers is saved first.
const llmPanel = ownLlmPanel({
  usual: "Online models", saveLabel: "Save and reload the toy",
  // With an own server in use the toy never met the online models: only their names are known.
  lines: () => T.modelLines(llmChoice.use !== "own" ? llmHealth : online ? { providers: online.map((name) => ({ name })) } : { state: "unchecked" }),
  check: () => { if (llmChoice.use !== "own") checkLlm(); },
  note: "The browser may ask to reach your local network: allow it. The address and key stay in this browser.",
  load: () => shownChoice(loadChoice(localStorage)),
  test: (choice) => testServer(withSavedKey(choice, loadChoice(localStorage)), location.origin),
  async save(choice) {
    try { saveChoice(localStorage, withSavedKey(choice, loadChoice(localStorage))); } catch { throw new Error("This browser did not let the page save the choice."); }
    clearTimeout(writeTimer);
    await saver.flush();
    location.reload();
  },
});
showCharacter();
ui.setHealth(T.healthItems({ mode: "idle", llmChange: true, llm: { state: "unchecked", providers: [{ name: "", state: "unchecked" }] }, voice: { off: true } }));

// One thing at a time: a grown-up's change first, then a new version.
function showBanner() {
  if (parentChanged) ui.setBanner("The toy's memory was changed on another page or device. Reload to get it: until then nothing new is saved here.", "Reload the toy", () => location.reload());
  else if (updateReady) ui.setBanner("A new version of the simulator is ready.", "Update", () => { versions.markUpdateReload(updateReady); location.reload(); });
}
const versions = watchUiVersion({ current: { ui: UI_VERSION }, url: "/version.json", onUpdate(v) { updateReady = v; showBanner(); } });

async function main() {
  document.addEventListener("pointerdown", ensureAudio, { once: true });
  document.addEventListener("click", firstClick, true);
  // Russian first, as on the toy; "говори по-английски" / "speak English" switches.
  const startLang = lang = new URLSearchParams(location.search).get("lang") === "en" ? "en" : "ru";
  loadOwnVoice();
  if (listening === "tiny" && wantsTiny(localStorage)) ears.load();
  const me = await (await api("/api/me")).json();
  user = me.user;
  online = me.providers;
  buildSha = me.build || "";
  const blobs = await (await api("/api/storage?versions=1")).json();
  if (!window.crossOriginIsolated) ui.setCaption("This browser blocked the toy's threads (no cross-origin isolation). Try Chrome, Edge, Firefox or Safari 16+.");
  // The first words are to be in the chosen voice too, if it comes soon.
  [M] = await Promise.all([createToy({ locateFile: (f) => "/" + f, ownLlm: (call) => request(llmChoice, call) }), tiny.settled()]);
  for (const [key, { value, updated }] of Object.entries(blobs)) {
    saver.versions.set(key, updated);
    const bytes = b64ToBytes(value);
    const p = M._malloc(bytes.length || 1);
    M.HEAPU8.set(bytes, p);
    withString(key, (k) => M._toy_preload(k, p, bytes.length));
    M._free(p);
  }
  const seed = (Math.random() * 0xffffffff) >>> 0;
  const own = llmChoice.use === "own";
  handVoice(); // before the start, which already says a line
  const llmOn = withString(startLang, (l) => withString(own ? "own" : me.providers.join(","), (p) => withString(llmChoice.model, (m) =>
    M._toy_start(l, DISPLAY.width, DISPLAY.height, DISPLAY.round, p, m, seed))));
  band = JSON.parse(takeString(M._toy_details())).profile?.bandOverride || "";
  if (muted) M._toy_press(3); // pressed while the toy was loading
  // The browser may first ask about the local network, and the brain would not
  // wait that long: the page makes the first call to the reviewer's own server.
  if (own) request(llmChoice, { method: "GET", path: "/v1/models", timeoutMs: 30000 }).then(checkLlm);
  else checkLlm();
  addLine("llm", llmOn ? "(LLM on: " + (own ? "my own server" : me.providers.join(", ")) + ")" : "(offline: the script's own rules)");
  perfStart(performance.now());
  setInterval(() => { timed(() => { M._toy_tick(); pumpAudio(); handleEvents(); greeting.step(); }); perfTick(performance.now()); }, 10);
  setInterval(() => timed(showStatus), 500);
  requestAnimationFrame(nextFrame);
  loadMarks();
  setInterval(loadMarks, 60000);
}

main().catch((e) => {
  console.error(e);
  ui.setCaption("The toy could not start: " + e.message);
});
