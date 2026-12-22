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
// The toy's recent lines by id (the WebAssembly keeps the same last 64), so
// a reviewer can mark or comment on any of them, not only the latest.
const SAID_MAX = 64;
const said = new Map(); // id -> { id, text, source, band, at, shot, li }
let lastSaidId = 0;
let buildSha = "";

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
  storage: { lastSavedAt: "", saves: 0, failures: 0, lastError: "" },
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
// Writes go back to the server, newest value per key, a moment after the toy saves.
const pendingWrites = new Map();
let writeTimer = 0;
// Keys a grown-up changed in the parent app (ADR 0008) since this page loaded:
// the toy here holds an older copy, so it stops writing them until reloaded.
const staleKeys = new Set();
function queueWrite(key, bytes) {
  if (staleKeys.has(key)) return;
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
        : { method: "PUT", body: bytes, headers: { "content-type": "application/octet-stream" } }).then((r) => {
          if (!r.ok) throw new Error("HTTP " + r.status);
        });
      parts.storage.saves++;
      parts.storage.lastSavedAt = new Date().toISOString();
    } catch (e) {
      parts.storage.failures++;
      parts.storage.lastError = key + ": " + e.message;
      console.warn("save failed", key, e);
    }
  }
  if (items.some(([k]) => k === "brain.feedback")) loadMarks();
}
addEventListener("pagehide", () => { if (pendingWrites.size) flushWrites(); });
try {
  new BroadcastChannel("smart-toy").onmessage = (e) => {
    if (e.data?.type !== "settings-changed") return;
    for (const key of e.data.keys ?? []) { staleKeys.add(key); pendingWrites.delete(key); }
    $("parentChanged").hidden = false;
  };
  $("reloadToy").addEventListener("click", () => location.reload());
} catch {}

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
  const t0 = performance.now();
  const use = used(parts.voice, { at: new Date().toISOString(), voice: v ? v.name : "", chars: text.length, startMs: -1, ms: -1, error: "" });
  u.onstart = () => { use.startMs = Math.round(performance.now() - t0); };
  u.onend = () => { use.ms = Math.round(performance.now() - t0); };
  u.onerror = (e) => { use.error = e.error || "error"; if (e.error !== "canceled" && e.error !== "interrupted") parts.voice.lastError = e.error; };
  speechSynthesis.speak(u);
}
function hush() { if ("speechSynthesis" in window) speechSynthesis.cancel(); }

// ------------------------------------------------------------------ screen
const canvas = $("screen");
const ctx = canvas.getContext("2d");
let character = ToyCharacters.load(localStorage), characterState = {};
const reducedMotion = matchMedia("(prefers-reduced-motion: reduce)");
$("character").value = character;
const threeIds=["trumbo","piko","momo"];
const pref=(key, fallback)=>{try{return localStorage.getItem("toy.3d."+key)??fallback}catch{return fallback}};
const persist=(key,value)=>{try{localStorage.setItem("toy.3d."+key,value)}catch{}};
function labelCharacter(){ canvas.setAttribute("aria-label", "Toy character: " + $("character").selectedOptions[0].textContent); $("companionControls").hidden=!threeIds.includes(character);canvas.classList.toggle("companion3d",threeIds.includes(character)); }
// "coat", not the older "material": everyone starts on long fur once.
const savedMaterial=pref("coat","1");$("material").value=["0","1","2","4","6"].includes(savedMaterial)?savedMaterial:"1";$("material").onchange=()=>persist("coat",$("material").value);
$("quality").selectedIndex=pref("quality","0")==="1"?1:0;$("quality").onchange=()=>persist("quality",$("quality").selectedIndex);
$("rotation").value=pref("rotation","18");$("rotation").oninput=()=>persist("rotation",$("rotation").value);
$("autoRotate").checked=pref("autoRotate","false")==="true";$("autoRotate").onchange=()=>persist("autoRotate",$("autoRotate").checked);
labelCharacter();
$("character").onchange = () => { character = ToyCharacters.save(localStorage, $("character").value); labelCharacter(); };
let lastDraw=-100,previewEpoch=performance.now(),renderRetryAt=0;
for(const id of ["movement","preview"])$(id).addEventListener("change",()=>{previewEpoch=performance.now()});
const companionAngle=now=>Number($("rotation").value)*Math.PI/180+($("autoRotate").checked&&!reducedMotion.matches?now*.00035:0);
const companionTime=now=>($("movement").selectedIndex||$("preview").selectedIndex?Math.max(0,now-previewEpoch):now)/1000;
$("drawing").selectedIndex=pref("drawing","0")==="1"?1:0;
$("drawing").onchange=()=>{persist("drawing",$("drawing").selectedIndex);furFailures=0;furRetryAt=0;fur?.pace.reset()};

// Trumbo's layered fur on the graphics chip. Without one, after errors, or when
// it is too slow here, the processor draws him as before.
let fur=null,furFailures=0,furRetryAt=0,furShown=false;
function drawFur(now) {
  const material=Number($("material").value);
  if(character!=="trumbo"||$("drawing").selectedIndex||!TrumboFur.has(material)||!M._toy_trumbo_pose||furFailures>2||now<furRetryAt)return false;
  try {
    fur??=new TrumboFur(M);
    const picture=fur.draw({material,quality:$("quality").selectedIndex,time:companionTime(now),rotation:companionAngle(now),reduced:reducedMotion.matches,preview:$("preview").selectedIndex,movement:$("movement").selectedIndex},now);
    if(fur.pace.lost){furFailures=9;console.warn("Fur: too slow on this device's graphics chip");return false}
    if(canvas.width!==picture.width||canvas.height!==picture.height){canvas.width=picture.width;canvas.height=picture.height}
    ctx.drawImage(picture,0,0);
    return true;
  } catch(error) {
    ++furFailures;furRetryAt=now+2000;fur=null;
    console.warn("Fur:",error);
    return false;
  }
}
function showDrawing() {
  const text=character!=="trumbo"?"":furShown?`Graphics chip, ${fur.pace.fps||"…"} pictures a second. Stroke his fur; drag beside him to turn him.`:$("drawing").selectedIndex||!TrumboFur.has(Number($("material").value))?"":"The graphics chip cannot draw the fur here, so the processor draws him.";
  if($("drawingInfo").textContent!==text)$("drawingInfo").textContent=text;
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
  drag={id:event.pointerId,x,y,startX:event.clientX,startY:event.clientY,moved:false,angle:Number($("rotation").value),hit:furShown?fur.pick(x,y):null};
  drag.turns=furShown&&!drag.hit;
  if(furShown)canvas.setPointerCapture(event.pointerId);
});
canvas.addEventListener("pointermove",event=>{
  if(drag?.id!==event.pointerId)return;
  drag.moved||=Math.hypot(event.clientX-drag.startX,event.clientY-drag.startY)>8;
  if(!drag.moved||!furShown)return;
  const [x,y]=pointOn(event);
  if(drag.turns){
    const slider=$("rotation"),angle=drag.angle+(x-drag.x)*280;
    slider.value=((angle+180)%360+360)%360-180;
    persist("rotation",slider.value);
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
// A finger on his fur must not scroll the page; beside him it still can.
canvas.addEventListener("touchstart",event=>{if(furShown&&event.touches.length===1&&fur.pick(...pointOn(event.touches[0])))event.preventDefault()},{passive:false});
function drawFrame(now=performance.now()) {
  requestAnimationFrame(drawFrame);
  if(document.hidden){fur?.pace.pause();return}
  if(now-lastDraw<32)return;
  lastDraw=now;
  furShown=drawFur(now);
  showDrawing();
  if(furShown){$("renderWarning").hidden=true;return}
  if(threeIds.includes(character)&&M._toy_companion_mesh&&now>=renderRetryAt){
    try {
    const w=$("quality").selectedIndex?480:360,h=w;
    if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
    const ptr=M._toy_companion_mesh(threeIds.indexOf(character),Number($("material").value),$("quality").selectedIndex,companionTime(now),companionAngle(now),reducedMotion.matches?1:0,$("preview").selectedIndex,$("movement").selectedIndex);
    const data=new Uint8ClampedArray(M.HEAPU8.buffer,ptr,w*h*4).slice();
    ctx.putImageData(new ImageData(data,w,h),0,0);
    $("renderWarning").hidden=true;
    return;
    } catch(error) {
      renderRetryAt=now+2000;
      $("renderWarning").textContent="3D rendering unavailable; showing original face while retrying.";
      $("renderWarning").hidden=false;
      console.warn("Companion renderer:",error);
    }
  }
  const ptr = M._toy_frame();
  if (ptr) {
    const w = M._toy_frame_width(), h = M._toy_frame_height();
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    if (character === "plush"||threeIds.includes(character)) {
      const img = new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, ptr, w * h * 4).slice(), w, h);
      ctx.putImageData(img, 0, 0);
    } else ToyCharacters.draw(ctx,w,h,character,now,{...characterState,listening:holding,speaking:voiceMode === "browser" ? !!window.speechSynthesis?.speaking : voiceMode === "babble" && !!audio && playEnd > audio.currentTime},reducedMotion.matches);
  }
}

// ------------------------------------------------------------------ conversation
const log = $("log");
function addLine(who, text, ev) {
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
  if (who === "toy" && ev && ev.id) {
    const entry = { id: ev.id, text, source: ev.source || "", band: ev.band || "", at: new Date().toISOString(), shot: "", li };
    said.set(entry.id, entry);
    lastSaidId = entry.id;
    // The face a moment after the line starts, when the mood has settled.
    setTimeout(() => { if (lastSaidId === entry.id) entry.shot = snapshot(); }, 250);
    while (said.size > SAID_MAX) {
      const [oldId, old] = said.entries().next().value;
      for (const b of old.li.querySelectorAll("button.markbtn")) b.remove();
      said.delete(oldId);
    }
    const acts = document.createElement("span");
    acts.className = "acts";
    const mk = document.createElement("button");
    mk.className = "markbtn";
    mk.textContent = "Mark";
    mk.title = "Mark this line as wrong for a child";
    mk.onclick = () => openMark(entry);
    const cm = document.createElement("button");
    cm.className = "markbtn";
    cm.textContent = "Comment";
    cm.title = "Comment on this line; the toy's state, face, log and last LLM calls go with it";
    cm.onclick = () => openComment(entry);
    acts.append(mk, cm);
    li.append(acts);
  }
  log.append(li);
  log.scrollTop = log.scrollHeight;
}

function handleEvents() {
  const events = JSON.parse(takeString(M._toy_take_events()));
  for (const e of events) {
    if (e.type === "log") { remember(e.a, e.b, e.id ? { id: e.id, source: e.source } : undefined); addLine(e.a, e.b, e); }
    else if (e.type === "say") { $("caption").textContent = e.a; lang = e.b || lang; sayLine(e.a, e.b); }
    else if (e.type === "hush") { remember("toy", "(hush)"); hush(); }
    else if (e.type === "store") queueWrite(e.a, b64ToBytes(e.b));
    else if (e.type === "remove") queueWrite(e.a, null);
  }
}

// The light by the title: does an LLM answer? A check asks for the providers'
// model lists, which uses no quota; real turns update it too.
let llmHealth = { state: "unchecked", providers: [] }, llmAskedAt = 0;
function checkLlm() {
  if (!M) return;
  llmAskedAt = performance.now();
  M._toy_llm_check();
}
function showLlm() {
  llmHealth = JSON.parse(takeString(M._toy_llm_health()));
  const light = ToyDiagnostics.llmLight(llmHealth);
  $("llmLight").className = "light " + light.level;
  if ($("llmText").textContent !== light.text) $("llmText").textContent = light.text;
  const every = light.level === "bad" ? 60000 : 300000;
  if (llmHealth.state !== "none" && !document.hidden && performance.now() - llmAskedAt > every) checkLlm();
  if ($("llmPanel").hidden) return;
  const rows = llmHealth.providers.map(ToyDiagnostics.describeProvider);
  if (!rows.length) rows.push("No provider has a key on the server, so the toy follows its own script.");
  $("llmList").replaceChildren(...rows.map((text) => { const li = document.createElement("li"); li.textContent = text; return li; }));
  $("llmChecked").textContent = llmHealth.checkedAt ? "Checked at " + new Date(llmHealth.checkedAt).toLocaleTimeString() : "";
  const turn = JSON.parse(takeString(M._toy_details())).turns.at(-1);
  $("llmTurn").textContent = !turn ? "" : "Last turn: " + (turn.llm === "answered" ? "answered in " + turn.llmMs + " ms" : turn.llm === "off" ? "no LLM" : turn.llm) +
    (turn.llmProblem ? " (" + turn.llmProblem + ")" : "") + (turn.noReaction ? "; no reply from it: " + turn.noReaction : "");
}
$("llmLight").onclick = () => {
  const open = $("llmPanel").hidden;
  $("llmPanel").hidden = !open;
  $("llmLight").setAttribute("aria-expanded", String(open));
  if (M) showLlm();
};
$("llmCheck").onclick = () => { $("llmChecked").textContent = "Checking…"; checkLlm(); };

let statusTimer = 0;
function showStatus() {
  showLlm();
  const s = JSON.parse(takeString(M._toy_status()));
  characterState = s;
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
let rec = null, holding = false, heard = "", hearingUse = null, talkAt = 0, letGoAt = 0;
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
  talkAt = performance.now();
  letGoAt = 0;
  hearingUse = used(parts.hearing, { at: new Date().toISOString(), input: Recognition ? "speech" : "none", lang, holdMs: 0, recogniseMs: -1, chars: 0, confidence: -1, error: "" });
  if (Recognition) {
    rec = new Recognition();
    rec.lang = lang === "en" ? "en-US" : "ru-RU";
    rec.interimResults = true;
    rec.continuous = true;
    rec.onresult = (e) => {
      heard = "";
      for (let i = 0; i < e.results.length; i++) heard += e.results[i][0].transcript;
      hearingUse.confidence = e.results[e.results.length - 1][0].confidence;
      $("caption").textContent = "… " + heard;
    };
    rec.onerror = (e) => { hearingUse.error = parts.hearing.lastError = e.error; console.warn("recognition", e.error); };
    rec.onend = () => finishTalk();
    try { rec.start(); } catch (e) { hearingUse.error = parts.hearing.lastError = String(e); console.warn(e); }
  }
}
function endTalk(ev) {
  if (!holding) return;
  ev && ev.preventDefault();
  $("talk").textContent = "…";
  letGoAt = performance.now();
  if (rec) { try { rec.stop(); } catch { finishTalk(); } } else finishTalk();
}
function finishTalk() {
  if (!holding) return;
  holding = false;
  rec = null;
  hearingUse.holdMs = Math.round((letGoAt || performance.now()) - talkAt);
  if (Recognition) hearingUse.recogniseMs = letGoAt ? Math.round(performance.now() - letGoAt) : 0;
  hearingUse.chars = heard.trim().length;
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
  used(parts.hearing, { at: new Date().toISOString(), input: "typed", lang, chars: text.length });
  withString(text, (p) => M._toy_child_says(p, 1));
}

// ------------------------------------------------------------------ marks
// Counts what is typed and grows the box with it, so a long note can be read
// whole before it is sent. Too long a text is shown, not cut.
function fitText(box) {
  const out = document.querySelector('.count[data-for="' + box.id + '"]');
  const c = ToyDiagnostics.counter(box.value, Number(out.dataset.max));
  out.textContent = c.level === "over" ? c.text + ", please shorten it" : c.text;
  out.className = "count " + c.level;
  box.setCustomValidity(c.level === "over" ? "At most " + out.dataset.max + " characters" : "");
  box.style.height = "auto";
  if (box.scrollHeight) box.style.height = box.scrollHeight + 2 + "px";
}
for (const id of ["note", "better", "commentText"]) $(id).addEventListener("input", () => fitText($(id)));

let markTarget = null;
// Which line, said how long ago, for the form's heading and the analysis.
function linesAgo(entry) {
  let n = 0;
  for (const id of said.keys()) if (id > entry.id) n++;
  return n;
}
function quoteFor(entry) {
  const ago = linesAgo(entry);
  return "“" + entry.text + "”" + (ago ? " (" + ago + (ago === 1 ? " line" : " lines") + " ago)" : " (the latest line)");
}
function openMark(entry) {
  markTarget = entry;
  $("commentForm").hidden = true;
  $("markLine").textContent = quoteFor(entry);
  $("note").value = "";
  $("better").value = "";
  $("mark").hidden = false;
  fitText($("note"));
  fitText($("better"));
  $("mark").scrollIntoView({ block: "nearest" });
  $("reason").focus();
}
$("markCancel").onclick = () => { $("mark").hidden = true; markTarget = null; };
$("mark").onsubmit = (e) => {
  e.preventDefault();
  const target = markTarget;
  if (!target) return;
  const reason = $("reason").value, note = $("note").value, better = $("better").value;
  const msg = withString(reason, (r) => withString(note, (n) =>
    withString(better, (b) => takeString(M._toy_mark_line(target.id, r, n, b)))));
  $("mark").hidden = true;
  markTarget = null;
  addLine("llm", "(" + msg + ")");
  $("hearing").textContent = msg;
  if (msg.startsWith("Marked")) {
    target.li.classList.add("marked");
    // The mark is already in the toy's memory; this copy carries the context
    // for the daily analysis, so try again once before giving up.
    const fields = { kind: "mark", category: reason, text: note, better };
    sendComment(fields, target)
      .catch(() => new Promise((ok) => setTimeout(ok, 3000)).then(() => sendComment(fields, target)))
      .catch((err) => {
        console.warn("mark context not saved", err);
        $("hearing").textContent = msg + " (its context could not be saved: " + err.message + ")";
      });
  }
};

// ------------------------------------------------------------------ comments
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
        voiceMode, bandOverride: $("band").value, lang, character,
        material: Number($("material").value), quality: $("quality").selectedIndex,
        movement: $("movement").selectedIndex, preview: $("preview").selectedIndex,
      },
      profile: details.profile,
      turns: details.turns,
      health: {
        llm: read("_toy_llm_health"),
        hearing: { supported: Boolean(Recognition), microphone: micPermission, ...parts.hearing },
        voice: {
          mode: voiceMode, supported: "speechSynthesis" in window, chosen: voice ? voice.name + " (" + voice.lang + ")" : "",
          voices: voices.length, audio: audio ? audio.state : "not started", ...parts.voice,
        },
        storage: { ...parts.storage, waiting: pendingWrites.size, parentChanged: staleKeys.size > 0 },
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
// target: the toy's line it is about, or null for a general comment.
async function sendComment(fields, target) {
  const ctx = toyContext();
  ctx.state.about = target
    ? { line: target.id, lineAt: target.at, band: target.band, linesAgo: linesAgo(target), latest: target.id === lastSaidId }
    : "general";
  ctx.log = ToyDiagnostics.sectionOf(trail, target ? target.id : 0);
  ctx.state.sizes = { log: JSON.stringify(ctx.log).length, llm: JSON.stringify(ctx.llm).length };
  const body = { ...fields, ...ctx, line: target ? target.text : "", source: target ? target.source : "", screenshot: target ? target.shot : "" };
  const r = await api("/api/comments", { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(body) });
  if (!r.ok) throw new Error("HTTP " + r.status);
  return (await r.json()).id;
}

let commentTarget = null;
// entry: a toy line from the conversation, or null for a general comment.
function openComment(entry) {
  commentTarget = entry;
  $("mark").hidden = true;
  $("commentTitle").textContent = entry ? "Comment on the toy's line" : "General comment";
  $("commentLine").textContent = entry ? quoteFor(entry) : "Not about one line: the toy, the conversation, this page or an idea.";
  $("commentTopic").value = entry ? "behaviour" : "idea";
  $("commentText").value = "";
  $("commentForm").hidden = false;
  fitText($("commentText"));
  $("commentForm").scrollIntoView({ block: "nearest" });
  $("commentText").focus();
}
$("commentOpen").onclick = () => openComment(null);
$("commentCancel").onclick = () => { $("commentForm").hidden = true; commentTarget = null; };
$("commentForm").onsubmit = async (e) => {
  e.preventDefault();
  const text = $("commentText").value.trim();
  if (!text) return;
  const target = commentTarget;
  $("commentForm").hidden = true;
  commentTarget = null;
  try {
    const id = await sendComment({ kind: target ? "comment" : "general", category: $("commentTopic").value, text }, target);
    if (target) target.li.classList.add("commented");
    $("hearing").textContent = "Comment #" + id + " saved with the toy's state, face, log and last LLM calls. Thank you!";
  } catch (err) {
    console.warn("comment not saved", err);
    $("hearing").textContent = "The comment could not be saved: " + err.message + ". Your text is still in the form; try again.";
    // Nothing typed is lost, unless another form was opened meanwhile.
    if ($("commentForm").hidden && $("mark").hidden) {
      commentTarget = target;
      $("commentForm").hidden = false;
      fitText($("commentText"));
    }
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
    if (!count) box.textContent = "No marks yet. Use Mark next to any of the toy's lines.";
  } catch (e) { $("marks").textContent = "Could not load marks."; }
}

// Whether the browser may use the microphone, where it tells.
let micPermission = "unknown";
navigator.permissions?.query({ name: "microphone" }).then((p) => {
  micPermission = p.state;
  p.onchange = () => { micPermission = p.state; };
}).catch(() => {});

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
  checkLlm();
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
