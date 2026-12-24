// The desktop simulator's side of the shared interface (sim-ui/, ADR 0010).
// The toy, its microphone and its voice are in toy-sim; this page shows what
// it sends and sends back what is pressed (docs/protocols/sim-ui-v1.md).
import { h, PerfPanel, SimUi } from "./sim-ui/index.js";
import * as T from "./toy-ui.js";
import { GROUP, KNOW, SET, SHEET, STATE } from "./toy-hints.js";
import { statePanel, storyFile } from "./toy-state.js";
import { readModels } from "./own-llm.js";
import { ownLlmPanel } from "./own-llm-panel.js";
import { scenarioLab } from "./scenario-lab.js";

const UI_VERSION = "0.19.0"; // the same as web/public/version.json
const FACE = [["bubo","Bubo · 3D"],["robot","Pip · robot"],["face", "Drawn face"]];
// Bubo and Pip are drawn by this page, from the toy's live state; toy-sim draws the others.
const OWN = ["bubo", "robot"];
let own = "";
try { own = localStorage.getItem("toy.local.character") ?? (localStorage.getItem("toy.local.bubo") === "1" ? "bubo" : ""); if (!OWN.includes(own)) own = ""; } catch {}
const pip = new PipRobot();
let ownLook={material:1,quality:0,drawing:0,rotation:18,autoRotate:false,movement:0,preview:0},bubo=null,buboFailed=false,ownEpoch=performance.now();
const reduced=matchMedia("(prefers-reduced-motion: reduce)");
const FACE_STYLES = [["plush", "Plush"], ["classic", "Classic"], ["eye", "One goggle eye"]];
const LOUD = 0.12; // microphone level that counts as speech

let socket = null, joined = false, info = null;
let live = { mode: "idle", mood: "neutral", muted: false, micOn: false, level: 0 };
const send = (t, more) => { if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify({ t, ...more })); };
const set = (id, value) => send("set", { id, value });

// ------------------------------------------------------------------ picture
const canvas = document.createElement("canvas");
canvas.width = canvas.height = 480;
canvas.className = "toy-canvas";
canvas.setAttribute("role", "img");
canvas.setAttribute("aria-label", "The toy");
const ctx = canvas.getContext("2d");
function drawOwn(now){
 const view={...ownLook,time:(now-ownEpoch)/1000,rotation:ownLook.rotation*Math.PI/180+(ownLook.autoRotate&&!reduced.matches?now*.00035:0),reduced:reduced.matches};
 canvas.classList.remove("round");
 if(own==="robot"){const w=view.quality?960:640;if(canvas.width!==w||canvas.height!==w)canvas.width=canvas.height=w;pip.draw(ctx,w,view,now,live);return;}
 if(!ownLook.drawing&&!buboFailed){try{bubo??=new BuboFur();const picture=bubo.draw(view,now,live);if(bubo.pace.lost)throw Error("GPU too slow");if(canvas.width!==picture.width||canvas.height!==picture.height)canvas.width=canvas.height=picture.width;ctx.drawImage(picture,0,0);return;}catch(e){buboFailed=true;console.warn("Bubo:",e);}}
 const w=ownLook.quality?480:360;if(canvas.width!==w||canvas.height!==w)canvas.width=canvas.height=w;BuboFur.fallback(ctx,w,w,view,live);
}
let ownLast=0;function animateOwn(now){requestAnimationFrame(animateOwn);if(!own||document.hidden){bubo?.pace.pause();return;}if(now-ownLast>=32){ownLast=now;drawOwn(now);}}
requestAnimationFrame(animateOwn);
function showPicture(buffer) {
  const head = new DataView(buffer), width = head.getUint16(2, true), height = head.getUint16(4, true);
  // Drawn with the next frame, and only then is another asked for: a hidden
  // window costs the toy nothing.
  requestAnimationFrame(() => {
    if(own){if(socket?.readyState===WebSocket.OPEN)socket.send("ok");return;}
    if (canvas.width !== width || canvas.height !== height) { canvas.width = width; canvas.height = height; }
    canvas.classList.toggle("round", head.getUint8(1) === 1);
    ctx.putImageData(new ImageData(new Uint8ClampedArray(buffer, 8), width, height), 0, 0);
    if (socket?.readyState === WebSocket.OPEN) socket.send("ok");
  });
}
const sendSize = () => send("view", { size: Math.round(canvas.getBoundingClientRect().width * devicePixelRatio) });
new ResizeObserver(sendSize).observe(canvas);

// A short touch is a tap; a drag over the fur strokes it, beside him it turns him.
let drag = null;
const pointOn = (e) => { const b = canvas.getBoundingClientRect(); return { x: (e.clientX - b.left) / b.width, y: (e.clientY - b.top) / b.height }; };
canvas.addEventListener("pointerdown", (e) => {
  if (!e.isPrimary || e.button) return;
  canvas.setPointerCapture(e.pointerId);
  drag = { startX: e.clientX, startY: e.clientY, at: pointOn(e), moved: false };if(own){drag.hit=own==="bubo"&&bubo&&!buboFailed&&!ownLook.drawing?bubo.pick(drag.at.x,drag.at.y):null;drag.angle=ownLook.rotation;}
});
canvas.addEventListener("pointermove", (e) => {
  if (!drag || !e.isPrimary) return;
  if (!drag.moved) {
    if (Math.hypot(e.clientX - drag.startX, e.clientY - drag.startY) <= 8) return;
    drag.moved = true;
    if(!own)send("hand", { do: "down", ...drag.at });
  }
  if(own==="robot")return;
  if(own){const p=pointOn(e);if(drag.hit&&bubo){const hit=bubo.pick(p.x,p.y);if(hit&&bubo.stroke(drag.hit,hit,performance.now()))drag.hit=hit;}else ownLook.rotation=Math.round(((drag.angle+(p.x-drag.at.x)*280+180)%360+360)%360-180);return;}
  send("hand", { do: "move", ...pointOn(e) });
});
canvas.addEventListener("pointerup", () => {
  if (drag) {if(!drag.moved)send("tap",drag.at);else if(!own)send("hand",{do:"up"}); }
  drag = null;
});
canvas.addEventListener("pointercancel", () => { if (drag?.moved&&!own) send("hand", { do: "up" }); drag = null; });

function snapshot() {
  try {
    const small = document.createElement("canvas");
    small.width = 480; small.height = Math.round(480 * canvas.height / canvas.width);
    small.getContext("2d").drawImage(canvas, 0, 0, small.width, small.height);
    return small.toDataURL("image/jpeg", 0.85);
  } catch { return ""; }
}

// ------------------------------------------------------------------ conversation
const ROLES = { toy: "device", child: "person" };
const SHOTS_MAX = 64;
const shots = new Map(); // the toy's face at its last lines
let lastLine = 0;
function addLine(m) {
  if (m.who === "llm" && !/^intent=|^\(offline|^\(concern|^\(LLM/.test(m.text)) return; // keep the provider chatter out
  const role = ROLES[m.who] ?? "note", id = String(m.n);
  ui.addLine({ id, role, who: T.WHO[role], text: m.text });
  if (role === "person" && !m.text.startsWith("(")) said.push(m.text.replace(/ \(sang\)$/, ""));
  if (role !== "device") return;
  ui.setCaption(m.text);
  lastLine = m.n;
  // The face a moment after the line starts, when the mood has settled.
  setTimeout(() => {
    if (lastLine !== m.n) return;
    shots.set(id, snapshot());
    if (shots.size > SHOTS_MAX) shots.delete(shots.keys().next().value);
  }, 250);
}

// ------------------------------------------------------------------ indicators
function showHealth() {
  if (!info) return;
  const mode = String(live.mode).toLowerCase(), listening = mode === "listening", toneOnly = /^(tone|silence)/.test(info.mic);
  ui.setMode(mode);
  ui.setMuted(live.muted);
  ui.setHealth(T.healthItems({
    mode, mood: live.mood, muted: live.muted, llm: info.llm, llmChange: !!info.llmChoice, llmTurn: T.turnText(info.history?.at(-1)),
    stateDetails: [...(info.step ? ["Step: " + info.step] : []), "Turns: " + info.turns, ...(info.bandNow ? ["Age band: " + info.bandNow] : [])],
    mic: { listening, level: live.level, available: info.micOpen || info.device || !toneOnly,
      problem: toneOnly && !info.device ? "No microphone: " + info.mic + ". Connect one and start the simulator again, or type." : "",
      details: ["Source: " + (info.device ? "the board's microphone" : info.mic), "Recognition: " + (info.hearing || "none, type instead")] },
    voice: { off: !info.voice || info.voice.off, speaking: mode === "speaking", name: info.voice?.name,
      problem: info.speakerOpen || info.device ? "" : "The PC's speaker is not open.",
      details: info.voice ? ["Pitch: " + signed(info.voice.pitch)] : [] },
    saving: { off: !info.storage, details: [info.storage ? "Kept on this computer in " + info.storage : "Memory is off: the toy forgets everything when it closes.",
      ...(info.cloud ? ["Marks, " + info.cloud] : [])] },
  }));
}
const signed = (n) => (n > 0 ? "+" : "") + n;

// ------------------------------------------------------------------ settings
function showSettings() {
  const k = info.looks, three = Boolean(own)||k.character !== "face", item = (id, label, kind, value, hint, more) => ({ id, label, kind, value, hint, ...more });
  const character = own || (three ? "trumbo" : "face");
  const looks = own==="robot"?{character,quality:String(ownLook.quality),movement:String(ownLook.movement),preview:String(ownLook.preview)}:own?{character,...ownLook,material:String(ownLook.material),quality:String(ownLook.quality),drawing:String(ownLook.drawing),movement:String(ownLook.movement),preview:String(ownLook.preview)}:{ character, ...(three ? { material: k.material, quality: k.quality, ...(character === "trumbo" ? { drawing: k.drawing } : {}),
    rotation: k.rotation, autoRotate: k.autoRotate, movement: k.movement, preview: k.preview } : {}) };
  ui.setSettings([
    { id: "talk", title: "Voice and language", hint: GROUP.talk, open: true, items: [
      ...(info.brain ? [item("lang", "Language", "select", info.lang, SET.lang, { options: T.choices(T.LOOKS.lang) })] : []),
      ...(info.voices ? [
        item("voice", "Voice", "select", info.voice.id, SET.voice, { options: T.choices(info.voices) }),
        item("pitch", "Pitch", "range", info.voice.pitch, SET.pitch, { min: info.pitchMin, max: info.pitchMax }),
        item("tryVoice", "Hear the voice", "button", undefined, SET.tryVoice),
        ...(info.favourites.length ? [item("favourite", "Favourite voices", "select", "", SET.favourite,
          { options: T.choices([["", "Choose…"], ...info.favourites.map((name, i) => [String(i), name])]) })] : []),
        item("keepVoice", "Keep as a favourite", "button", undefined, SET.keepVoice),
      ] : []),
      ...(info.openTalk === undefined ? [] : [item("openTalk", "Talk without a squeeze", "toggle", info.openTalk, SET.openTalk)]),
      ...(info.laptopSpeaker === undefined ? [] : [item("laptopSpeaker", "Also play on this PC", "toggle", info.laptopSpeaker, SET.laptopSpeaker)]),
    ] },
    { id: "looks", title: "Looks", hint: GROUP.looks, open: true, items: [
      ...T.looksItems(looks, FACE),
      ...(three ? [] : [
        item("face", "Face", "select", info.face, SET.face, { options: T.choices(FACE_STYLES) }),
        item("screen", "Screen", "select", info.screen, SET.screen, { options: T.choices(info.screens) }),
      ]),
      item("drawnBy", "Drawn by", "info", own==="robot"?"Processor · Pip":own?(buboFailed||ownLook.drawing?"Processor · Bubo illustration":"Graphics chip · Bubo"):info.drawnBy, SET.drawnBy),
      item("lively", "Small moods of its own", "toggle", info.lively, SET.lively),
    ] },
    ...(info.llmChoice ? [{ id: "model", title: "Language model", hint: GROUP.model, items: T.modelItems(info.llmChoice.use === "own", USUAL) }] : []),
    ...(info.brain ? [{ id: "child", title: "The child", hint: GROUP.child, items: [
      item("band", "Age band", "select", info.band, SET.band, { options: T.bandChoices() }),
      item("bandNow", "In use now", "info", info.bandNow, SET.bandNow),
      ...(info.llmOn === undefined ? [] : [item("llmOn", "Use the LLM", "toggle", info.llmOn, SET.llmOn)]),
    ] }] : []),
    { id: "body", title: "The toy's body", hint: GROUP.body, items: [
      item("battery", "Battery", "range", info.battery, SET.battery, { min: 0, max: 100, unit: "%" }),
      item("charging", "Charging", "toggle", info.charging, SET.charging),
      item("temperature", "Temperature", "range", info.temperature, SET.temperature, { min: -10, max: 90, unit: "°" }),
      item("shutter", "Camera shutter closed", "toggle", info.shutter, SET.shutter),
      item("shake", "Shake the toy", "button", undefined, SET.shake),
      item("hold", "Long silent hold", "button", undefined, SET.hold),
      item("board", "Board", "info", info.device ? "Connected" : "None", SET.board),
    ] },
  ]);
}
function onSetting(id, value) {
  if (id === "llmChange") return llmPanel.open();
  if(id==="character"){own=OWN.includes(value)?value:"";try{localStorage.setItem("toy.local.character",own)}catch{}if(own){ownLook.material=1;ownLook.drawing=0;buboFailed=false;ownEpoch=performance.now();showSettings();return;}}
  if(own&&id in ownLook){ownLook[id]=id==="autoRotate"?Boolean(value):Number(value);if(id==="drawing"){buboFailed=false;bubo?.pace.reset();}if(id==="movement"||id==="preview")ownEpoch=performance.now();showSettings();return;}
  if (id === "character") value = value === "face" ? "face" : String(T.LOOKS.character.findIndex(([name]) => name === value));
  if (id === "favourite" && value === "") return;
  set(id, value);
}

// The sheet with what the toy knows and the saved marks.
const toyFile = statePanel({
  ask: (request) => ask("state", request),
  changed() {}, // toy-sim sends the new memory by itself
});
// The memory a story left, for the toy itself: the same questions as for a file.
function keepStory(record) {
  document.querySelector('dialog[data-sheet="scenarios"]')?.close();
  ui.openSheet("memory");
  toyFile.offer((mine) => storyFile(record, mine));
}
const memory = document.createElement("div"), known = document.createElement("div"), marks = document.createElement("div"), cloud = document.createElement("p");
known.className = marks.className = "marks";
const button = (label, hint, run) => h("button", { type: "button", class: "su-button", hint, onclick: run }, label);
const sendNow = button("Send now", KNOW.sync, () => send("sync"));
{
  const title = (text, hint) => h("h3", {}, h("span", { hint }, text));
  memory.append(title("About the child", KNOW.about), known, title("The toy as a file", STATE.title), toyFile.node, title("Marks the toy learns from", KNOW.marks), marks, title("Sent to the reviewers", KNOW.sent), cloud, sendNow);
}
function showMemory() {
  known.textContent = info.memory || "Nothing yet.";
  cloud.textContent = info.cloud ? info.cloud.replace(/^cloud: /, "") : "This simulator keeps its marks here only: sending is not set up.";
  sendNow.hidden = !info.cloudWaiting;
  const now = JSON.stringify(info.marks ?? []);
  if (marks.dataset.shown === now) return;
  marks.dataset.shown = now;
  marks.replaceChildren(...(info.marks ?? []).map((m, index) => {
    const row = document.createElement("div"), who = document.createElement("span");
    who.className = "who";
    who.textContent = m.reason;
    row.append(who, ` · ${m.day} · ${m.child || "family"} · band ${m.band || "?"}${m.active ? "" : " · off"} · ${m.source}\n  “${m.line}”` +
      (m.note ? "\n  note: " + m.note : "") + (m.better ? "\n  better: “" + m.better + "”" : "") + "\n",
      button(m.active ? "Switch off" : "Switch on", KNOW.toggle, () => send("note", { do: "toggle", index, line: m.line })), " ",
      button("Delete", KNOW.remove, () => send("note", { do: "delete", index, line: m.line })));
    return row;
  }));
  if (!info.marks?.length) marks.textContent = "No marks yet. Use the flag beside any of the toy's lines.";
}

// ------------------------------------------------------------------ marks
const waiting = new Map(); // request -> { ok, fail }
let requests = 0;
// Sends something toy-sim answers with the same number.
function ask(t, more, seconds = 10) {
  if (!joined) return Promise.reject(new Error("the simulator has stopped"));
  const request = ++requests;
  return new Promise((ok, fail) => {
    waiting.set(request, { ok, fail });
    setTimeout(() => { if (waiting.delete(request)) fail(new Error("the simulator did not answer")); }, seconds * 1000);
    send(t, { request, ...more });
  });
}
function answered(request) {
  const w = waiting.get(request);
  waiting.delete(request);
  return w;
}
const onMark = (draft) => ask("mark", { kind: T.markKind(draft), category: draft.topic, line: draft.line ? Number(draft.line.id) : 0, lineText: draft.line?.text ?? "", lineRole: draft.line?.role ?? "", at: draft.at, text: draft.note, better: draft.better,
  shotThen: draft.line ? shots.get(draft.line.id) ?? "" : "", shotNow: snapshot(), shotWindow: draft.windowShot,
  userAgent: navigator.userAgent, screen: innerWidth + "x" + innerHeight, ui: UI_VERSION });

// ------------------------------------------------------------------ language model
const USUAL = "Default models";
const llmPanel = ownLlmPanel({
  usual: USUAL, saveLabel: "Save",
  lines: () => T.modelLines(info.llmDefaults), picks: () => T.modelPicks(info.llmDefaults), now: () => T.modelNow(info.llmDefaults), check: () => send("check-llm", { defaults: true }),
  note: "The address and key are kept on this computer, in the simulator's folder.",
  load: () => info.llmChoice,
  async test(choice) {
    const r = await ask("llm-test", choice, 15);
    return r.status ? readModels(choice, r)
      : { ok: false, models: [], message: `No answer (${r.text}). Check the address, that the server is running, and, on another computer, that it listens on the network (Ollama: OLLAMA_HOST=0.0.0.0).` };
  },
  save: (choice) => ask("llm-use", choice).then((text) => ui.toast(text)),
});

// ------------------------------------------------------------------ conversations played to models
let labRequests = 0;
const labWaiting = new Map(); // request -> { ok, fail }
const lab = (what, more) => new Promise((ok, fail) => {
  if (!joined) return fail(new Error("the simulator has stopped"));
  const request = ++labRequests;
  labWaiting.set(request, { ok, fail });
  send("scenarios", { do: what, request, ...more });
});
let modelsAsked = null; // the list comes later, as an event
const said = []; // the child's lines in this run, for a conversation of one's own
const { panel, sheet } = await scenarioLab({
  host: {
    models: () => new Promise((ok, fail) => { modelsAsked = ok; lab("models").catch(fail); }),
    start: (plan) => lab("start", { plan }),
    stop() { lab("stop").catch(() => {}); },
    decide: (choice) => lab("decide", choice),
    look() { lab("look").catch(() => {}); },
    runs: () => lab("runs"),
    run: (id) => lab("run", { id }),
    keep: (record) => lab("keep", { record }),
    forget: (id) => lab("forget", { id }),
    adopt: keepStory,
  },
  conversation: () => ({ lang: info?.lang ?? "ru", lines: said.slice(-60) }),
  ownHint: "Kept in this window's browser storage. Its runs also go to the server when that is set up, where every reviewer can read them: leave out what a real child said.",
});

// ------------------------------------------------------------------ performance report
const perfWaiting = new Map(); // request -> { ok, fail }
const perfPanel = new PerfPanel({
  rows: (days) => new Promise((ok, fail) => {
    if (!joined) return fail(new Error("the simulator has stopped"));
    const request = ++requests;
    perfWaiting.set(request, { ok, fail });
    send("perf", { request, days });
  }),
}, [
  "Written by toy-sim to perf/ in its storage folder, a file a day, kept 90 days: a sample each 30 seconds, every answer and every request to a model. No words and no names are in it. Nothing leaves this computer.",
  "Processor and memory are toy-sim's own. This window is a browser and a local model is a server: both are separate programs, which only the whole computer's load includes.",
  "Queries are the toy's own. Written conversations keep their own figures under Conversations.",
]);

// ------------------------------------------------------------------ start
const ui = new SimUi(document.body, {
  title: "Smart toy simulator", version: UI_VERSION, storageKey: "toy.ui", noteMax: T.NOTE_MAX,
  topics: T.TOPICS, textPlaceholder: T.TEXT_PLACEHOLDER, restartHint: T.RESTART_HINT, roleHints: T.ROLE_HINTS,
  help: T.help([{ title: "About this window", items: [
    ["Where the toy runs", "In toy-sim on this computer. Closing this window stops it."],
    ["Speech", "Your PC's microphone and speaker. The recognition and the voice run on this computer."],
    ["What is kept", "The toy's memory, on this computer. Marks also go to the reviewers' database when that is set up."],
    ["Language model", "Press the LLM light, or open Settings, to switch between the default models and your own server."],
    ["The earlier window", "Start toy-sim with --classic-window."],
  ] }]),
  sheets: [{ id: "memory", title: "Memory and marks", hint: SHEET.memory, icon: "memory", content: memory, onOpen: () => toyFile.opened() }, sheet,
    { id: "perf", title: "Performance", hint: SHEET.perf, icon: "gauge", content: perfPanel.node, wide: true, onOpen: () => perfPanel.opened() }],
  talk: { begin() { send("talk", { on: true }); }, end() { send("talk", { on: false }); }, cancel() { send("stop"); } },
  // The microphone is right here: only the last syllable needs a moment. The toy itself ends a turn at 20 s.
  timing: { tailMinMs: 300, quietMs: 300, tailMaxMs: 1500, maxMs: 19000 },
  onText(text) { send("say", { text }); },
  onStop() { send("stop"); },
  onMute(on) { if (on && ui.talk.listening) ui.talk.abort(); send("mute", { on }); },
  onRestart() { send("restart"); },
  onSetting, onMark,
  onHealthAction(id, action) { if (action === "change") llmPanel.open(); else if (id === "llm") { send("check-llm"); ui.toast("Asking the models…"); } },
});
ui.stage.append(canvas);
ui.setHealth(T.healthItems({ mode: "idle", llm: { state: "unchecked", providers: [{ name: "", state: "unchecked" }] }, voice: { off: true } }));

const handlers = {
  hello() {
    // A simulator started again: this page may be older than it.
    if (joined === null) return location.reload();
    joined = true;
    sendSize();
  },
  line: addLine,
  live(m) { live = m; if (m.level > LOUD) ui.talk.heard(); showHealth(); },
  info(m) { info = m; showSettings(); showMemory(); showHealth(); if (m.llmDefaults) llmPanel.refresh(); },
  scenario({ event }) { if (event.ev === "models") modelsAsked?.(event); else panel.event(event); },
  scenarios(m) {
    const w = labWaiting.get(m.request);
    labWaiting.delete(m.request);
    m.error ? w?.fail(new Error(m.error)) : w?.ok(m.data);
  },
  perf(m) {
    const w = perfWaiting.get(m.request);
    perfWaiting.delete(m.request);
    m.on ? w?.ok(m.rows) : w?.fail(new Error("the log is off. It needs a storage folder, and --perf-log must not be off."));
  },
  notice(m) { ui.toast(m.text); },
  marked(m) {
    const w = answered(m.request);
    // 'marked not funny for the family: "the line" [script]': the line is on the screen already.
    const words = m.text.replace(/: ".*$/s, ".").replace(/^./, (c) => c.toUpperCase());
    m.ok ? w?.ok(words) : w?.fail(new Error(words));
  },
  state(m) { answered(m.request)?.ok(m); },
  "llm-tested"(m) { answered(m.request)?.ok(m); },
  "llm-used"(m) { const w = answered(m.request); m.ok ? w?.ok(m.text) : w?.fail(new Error(m.text)); },
};
function connect() {
  socket = new WebSocket("ws://" + location.host + "/ws");
  socket.binaryType = "arraybuffer";
  socket.onmessage = (e) => { if (typeof e.data !== "string") return showPicture(e.data); const m = JSON.parse(e.data); handlers[m.t]?.(m); };
  socket.onclose = () => {
    if (joined) {
      joined = null;
      if (ui.talk.listening) ui.talk.abort();
      panel.lost();
      for (const w of labWaiting.values()) w.fail(new Error("the simulator has stopped"));
      labWaiting.clear();
      for (const w of perfWaiting.values()) w.fail(new Error("the simulator has stopped"));
      perfWaiting.clear();
      ui.setBanner("The simulator has stopped. Start toy-sim again and this window comes back by itself.", "Try now", () => location.reload());
    }
    setTimeout(connect, 1000);
  };
}
connect();
