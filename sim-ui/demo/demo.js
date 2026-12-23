// A pretend simulator, to look at the interface without a device behind it.
import { SimUi } from "../dist/index.js";

let n = 0;
const said = (role, text, more) => ui.addLine({ id: String(++n), role, who: { device: "Toy", person: "Child", note: "Note" }[role], text, ...more });
const values = { voice: "irina", pitch: 3, spin: false };
const settings = () => ui.setSettings([
  { id: "voice", title: "Voice", open: true, items: [
    { id: "voice", label: "Voice", kind: "select", value: values.voice, hint: "Who speaks for the toy.", options: [{ value: "irina", label: "Irina (ru)" }, { value: "zira", label: "Zira (en)" }] },
    { id: "pitch", label: "Pitch", kind: "range", min: -6, max: 12, unit: " st", value: values.pitch },
    { id: "try", label: "Hear it", kind: "button" }] },
  { id: "look", title: "Looks", items: [{ id: "spin", label: "Turn slowly", kind: "toggle", value: values.spin }] },
]);

const ui = new SimUi(document.body, {
  title: "Toy simulator", version: "demo", storageKey: "sim-ui.demo", noteMax: 500,
  textPlaceholder: "Type what the child says", restartHint: "The toy forgets the child and starts again.",
  topics: [
    { id: "too_hard", label: "Too hard", on: ["device"], better: true, noteOptional: true },
    { id: "rude", label: "Rude", on: ["device"], better: true, noteOptional: true, hint: "Not how one talks to a child." },
    { id: "speech", label: "Misheard", on: ["person", "none"] },
    { id: "bug", label: "Something broke", on: ["device", "person", "note", "none"] }],
  help: [{ title: "Talking", items: [["Hold to talk", "Listens while held."], ["Space", "The same, from the keyboard."]] }],
  talk: { begin: () => health("listening"), end: () => { said("person", "Привет!"); health("idle"); }, cancel: () => health("idle") },
  onText: (t) => said("person", t, { meta: "typed" }),
  onStop: () => ui.toast("Stopped"), onMute: () => {}, onRestart: () => ui.clearLines(),
  onSetting: (id, v) => { values[id] = v; settings(); },
  onMark: async (draft) => { globalThis.lastMark = draft; return "Mark saved"; },
});
function health(mode) {
  ui.setMode(mode);
  ui.setHealth([
    { id: "state", label: "Toy", value: mode === "listening" ? "Listening" : "Waiting", level: mode === "listening" ? "active" : "ok" },
    { id: "mood", label: "Mood", value: "Curious", level: "ok" },
    { id: "llm", label: "LLM", value: "gemini-3-flash-lite · 0.6 s", level: "ok", hint: "The model that writes his answers.", details: ["gemini: ready, last answer 640 ms", "groq: resting, next try in 40 s"], action: "Check now" },
    { id: "mic", label: "Microphone", value: mode === "listening" ? "Hearing" : "Ready", level: mode === "listening" ? "active" : "ok", meter: mode === "listening" ? 0.6 : 0 },
    { id: "voice", label: "Voice", value: "Irina", level: "warn" },
    { id: "saving", label: "Memory", value: "Not saved", level: "bad" },
  ]);
}
const c = document.createElement("canvas");
c.width = c.height = 480;
const g = c.getContext("2d");
g.fillStyle = "#4aa6a8"; g.beginPath(); g.arc(240, 250, 170, 0, 7); g.fill();
g.fillStyle = "#1f1510"; for (const x of [180, 300]) { g.beginPath(); g.arc(x, 220, 20, 0, 7); g.fill(); }
ui.stage.append(c);
health("idle");
settings();
for (let i = 0; i < 6; i++) {
  said("device", "Привет! Я Трамбо, маленький слонёнок. А как тебя зовут, и что ты любишь делать больше всего на свете?", { meta: "script" });
  said("person", "Меня зовут Маша", { meta: "speech" });
  said("note", "intent=name (rules)");
}
ui.setCaption("Привет! Я Трамбо, маленький слонёнок. А как тебя зовут?");
globalThis.ui = ui;
