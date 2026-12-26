// What both simulators (this page and the desktop toy-sim) tell the shared
// interface (sim-ui/): the words, the reasons for a mark and the indicators.
// Pure functions, tested in web/test/toy-ui.test.mjs; the desktop toy-sim embeds the file.
import "./diagnostics.js";
import { joinHints } from "./sim-ui/hint.js";
import { ACTION, CHOICE, HEALTH, MODE, ROLE, SET, TOPIC, VALUE } from "./toy-hints.js";
const { describeProvider } = globalThis.ToyDiagnostics;

export const NOTE_MAX = 500;
export const TEXT_PLACEHOLDER = "Type what the child says";
export const ROLE_HINTS = ROLE;
export const WHO = { device: "Toy", person: "Child", note: "Brain" };

// ADR 0003 reasons, for the toy's own lines: the toy learns from these.
const reason = (id, label) => ({ id, label, hint: TOPIC[id], on: ["device"], better: true, noteOptional: true });
const REASONS = [
  reason("too_hard", "Too hard"),
  reason("too_easy", "Too easy"),
  reason("scary", "Scary"),
  reason("rude", "Rude"),
  reason("not_funny", "Not funny"),
  reason("wrong_for_age", "Wrong for the age"),
  reason("wrong_fact", "Wrong fact"),
  reason("other", "Other"),
];
export const TOPICS = [
  ...REASONS,
  { id: "speech", label: "Misheard or voice", hint: TOPIC.speech, on: ["person", "none", "device"] },
  { id: "behaviour", label: "What the toy did", hint: TOPIC.behaviour, on: ["none", "person", "note", "device"] },
  { id: "bug", label: "Something broke", hint: TOPIC.bug, on: ["none", "person", "note", "device"] },
  { id: "ui", label: "This window", hint: TOPIC.ui, on: ["none"] },
  { id: "idea", label: "An idea", hint: TOPIC.idea, on: ["none", "note"] },
];

/** The kind of the saved row: a mark the toy learns from, a comment on a line, or a general one. */
export function markKind(draft) {
  if (!draft.line) return "general";
  return REASONS.some((r) => r.id === draft.topic) ? "mark" : "comment";
}

export const LOOKS = {
  character: [["trumbo", "Trumbo · 3D"]],
  material: [["0", "Plush fabric"], ["1", "Long fur"], ["2", "Smooth skin"], ["4", "Velvet"], ["6", "Short fur"]],
  quality: [["0", "Balanced"], ["1", "Detailed"]],
  drawing: [["0", "Graphics chip · soft fur"], ["1", "Processor"]],
  movement: ["Automatic", "Stand on rear paws", "Wave one paw", "Gesture with both paws", "Jump", "Trumpet", "Dance", "Wave an ear", "Peekaboo with ears"].map((l, i) => [String(i), l]),
  preview: ["Live toy", "Listening", "Thinking", "Speaking", "Sleepy", "Happy", "Excited", "Surprised", "Sad", "Curious", "Caring", "Singing"].map((l, i) => [String(i), l]),
  band: [["", "From the age"], ["2", "2"], ["3-4", "3–4"], ["5-6", "5–6"], ["7-8", "7–8"], ["9-10+", "9–10+"]],
  lang: [["ru", "Русский"], ["en", "English"]],
};
/** hints: what each value means, by the value. */
export const choices = (pairs, hints = {}) => pairs.map(([value, label]) => ({ value, label, hint: hints[value] }));

/** The age bands to choose from. */
export const bandChoices = () => choices(LOOKS.band, CHOICE.band);

/** The settings of the toy's looks, the same list in both simulators. v: the values now; only: ids to leave out. */
export function looksItems(v, more = []) {
  const all = [
    { id: "character", label: "Character", kind: "select", options: choices([...LOOKS.character, ...more]), hint: SET.character },
    { id: "material", label: "Coat", kind: "select", options: choices(LOOKS.material), hint: SET.material },
    { id: "quality", label: "Detail", kind: "select", options: choices(LOOKS.quality, CHOICE.quality), hint: SET.quality },
    { id: "drawing", label: "Drawing", kind: "select", options: choices(LOOKS.drawing, CHOICE.drawing), hint: SET.drawing },
    { id: "rotation", label: "Turned by", kind: "range", min: -180, max: 180, unit: "°", hint: SET.rotation },
    { id: "autoRotate", label: "Turn slowly", kind: "toggle", hint: SET.autoRotate },
    { id: "movement", label: "Movement", kind: "select", options: choices(["bubo", "robot"].includes(v.character) ? ["Automatic","Stretch on toes","Wave one hand","Gesture with both hands","Jump","Cheer","Dance","Playful tilt","Peekaboo"].map((label,i)=>[String(i),label]) : LOOKS.movement), hint: SET.movement },
    { id: "preview", label: "Show as if", kind: "select", options: choices(LOOKS.preview), hint: SET.preview },
  ];
  return all.filter((i) => v[i.id] !== undefined).map((i) => ({ ...i, value: v[i.id] }));
}

const MODES = {
  idle: ["Waiting", "ok"], listening: ["Listening", "active"], thinking: ["Thinking", "ok"],
  speaking: ["Speaking", "ok"], resting: ["Resting", "warn"],
};
const cap = (s) => (s ? s[0].toUpperCase() + s.slice(1) : "");
/** "@cf/meta/llama-3.3-70b-instruct" -> "llama-3.3-70b-instruct" */
export const shortModel = (m) => String(m || "").split("/").pop().replace(/:free$|\.gguf$/i, "");

function llmItem(llm, turn, change) {
  const list = llm.providers || [], first = list.find((p) => p.state === "ready");
  const item = { id: "llm", label: "LLM", action: list.length ? "Check now" : undefined,
    actionHint: ACTION.check,
    actions: change ? [{ id: "change", label: "Change model", hint: ACTION.change }] : undefined, hint: HEALTH.llm };
  const means = (value) => joinHints(HEALTH.llm, value);
  item.details = list.length ? [...(first && list.length > 1 ? ["Answers now: " + first.name] : []), ...list.map(describeProvider)] : ["No model is set up, so the toy follows its own script."];
  if (llm.checkedAt) item.details.push("Checked at " + new Date(llm.checkedAt).toLocaleTimeString());
  if (turn) item.details.push(turn);
  if (llm.state === "none" || !list.length) return { ...item, value: "None, script only", level: "bad", hint: means(VALUE.llmNone) };
  if (llm.state === "unchecked") return { ...item, value: "Checking…", level: "idle", hint: means(VALUE.llmChecking) };
  if (!first) return { ...item, value: "Not answering", level: "bad", hint: means(VALUE.llmOut) };
  // One that is off (no such server, a refused key) is not this one's trouble; one that rests was in use.
  const spare = list.slice(0, list.indexOf(first)).some((p) => p.state === "resting");
  return { ...item, label: "LLM · " + first.name, value: (shortModel(first.model) || first.name) + (first.lastMs ? " · " + (first.lastMs / 1000).toFixed(1) + " s" : ""),
    level: spare ? "warn" : "ok", hint: spare ? means(VALUE.llmSpare) : item.hint };
}

/**
 * The six indicators, always in this order.
 * s: { mode, mood, moodDetails, stateDetails, muted, llm, llmTurn, llmChange (the model can be changed here),
 *      mic: { listening, available, level, problem, details }, voice: { name, speaking, off, problem, details },
 *      saving: { waiting, failed, off, details } }
 */
export function healthItems(s) {
  const [modeText, modeLevel] = MODES[String(s.mode || "idle").toLowerCase()] ?? [cap(s.mode), "ok"];
  const mic = s.mic ?? {}, voice = s.voice ?? {}, saving = s.saving ?? {};
  const mood = String(s.mood || "neutral").toLowerCase();
  return [
    { id: "state", label: "Toy", value: modeText, level: modeLevel, hint: joinHints(HEALTH.state, MODE[String(s.mode || "idle").toLowerCase()]), details: s.stateDetails },
    { id: "mood", label: "Mood", value: mood === "neutral" ? "Calm" : cap(mood), level: "ok", hint: HEALTH.mood, details: s.moodDetails },
    llmItem(s.llm ?? { state: "none" }, s.llmTurn, s.llmChange),
    { id: "mic", label: "Microphone", details: [...(mic.problem ? [mic.problem] : []), ...(mic.details ?? [])], meter: mic.level === undefined ? undefined : mic.listening ? mic.level : 0,
      ...(s.muted ? { value: "Muted", level: "warn", hint: joinHints(HEALTH.mic, VALUE.micMuted) } : mic.available === false ? { value: "None, type", level: "warn", hint: joinHints(HEALTH.mic, VALUE.micNone) }
        : mic.listening ? { value: "Listening", level: "active", hint: joinHints(HEALTH.mic, MODE.listening) }
        : mic.problem ? { value: "Problem", level: "bad", hint: joinHints(HEALTH.mic, VALUE.micProblem) } : { value: "Ready", level: "ok", hint: joinHints(HEALTH.mic, VALUE.micReady) }) },
    { id: "voice", label: "Voice", hint: joinHints(HEALTH.voice, voice.off ? VALUE.voiceOff : (voice.problem || !voice.name) && VALUE.voiceProblem), details: [...(voice.problem ? [voice.problem] : []), ...(voice.details ?? [])],
      value: voice.off ? "Captions only" : (voice.speaking ? "▶ " : "") + (voice.name || "None"), level: voice.off ? "idle" : voice.problem || !voice.name ? "bad" : "ok" },
    { id: "saving", label: "Memory", details: saving.details,
      ...(saving.failed ? { value: "Not saved", level: "bad", hint: joinHints(HEALTH.saving, VALUE.notSaved) } : saving.off ? { value: "Not kept", level: "idle", hint: joinHints(HEALTH.saving, VALUE.notKept) }
        : saving.waiting ? { value: "Saving…", level: "idle", hint: joinHints(HEALTH.saving, VALUE.saving) } : { value: "Saved", level: "ok", hint: joinHints(HEALTH.saving, VALUE.saved) }) },
  ];
}

/** The usual models in the order they are tried, from LlmChain::healthJson; one without a state is only named. */
export function modelLines(health) {
  const list = health.providers || [];
  if (list.length) return list.map((p) => (p.state ? describeProvider(p) : p.name));
  return [health.state === "unchecked" ? "Checking…" : "None is set up, so the toy would follow its own script."];
}

/** The usual models to pick from, when there is more than one. */
export const modelPicks = (health) => (health?.providers?.length > 1 ? health.providers.map((p) => ({ name: p.name, text: describeProvider(p), ready: p.state === "ready" })) : []);

/** Which of the usual models answers at the moment. */
export function modelNow(health) {
  const p = health?.providers?.find((x) => x.state === "ready");
  return p ? "Answers now: " + p.name + (p.model ? " (" + shortModel(p.model) + ")" : "") : "";
}

/** The settings about the model: `own`, and what the usual models are called here. */
export const modelItems = (own, usual) => [
  { id: "llmNow", label: "In use", kind: "info", value: own ? "My own server" : usual, hint: SET.llmNow },
  { id: "llmChange", label: "Change the model", kind: "button", hint: ACTION.change },
];

/** "Last turn: answered in 640 ms", from a turn of bridge::turnsJson. */
export function turnText(turn) {
  if (!turn) return "";
  const how = turn.llm === "answered" ? "answered in " + turn.llmMs + " ms" : turn.llm === "off" ? "no LLM" : turn.llm;
  return "Last turn: " + how + (turn.llmProblem ? " (" + turn.llmProblem + ")" : "") + (turn.noReaction ? "; no reply from it: " + turn.noReaction : "");
}

/** The help both simulators share; each adds its own sections. */
export const help = (more = []) => [
  { title: "Talking", items: [
    ["Hold to talk", "Hold the button, speak, let go. It listens a moment longer, so the last word is not cut."],
    ["Tap to talk", "Tap once to start and once more to stop. Easier on a phone than holding."],
    ["Space", "The same as the button: hold it, or press it briefly."],
    ["Type", "The box above the conversation says what the child would say. It works while muted, too."],
    ["Stop", "The toy falls silent at once. A turn that is still listening is thrown away."],
    ["Mute", "Switches the microphone off, like the switch on the toy."],
    ["Start over", "Under Memory and marks. The toy forgets the child after you confirm, and the earlier toy can be brought back for seven days. Said aloud, the toy asks first, too."],
  ] },
  { title: "The toy", items: [
    ["Tap the toy", "It giggles. Trumbo's ears answer too."],
    ["Drag over the fur", "Strokes it."],
    ["Drag beside him", "Turns him."],
    ["Arrows apart on the picture", "Shows the toy as large as the screen allows. You can still talk to it. Press again, or Escape, to bring the conversation back."],
    ["Arrow on the picture", "Folds the picture away to make room for the conversation."],
  ] },
  { title: "Conversations", items: [
    ["Run", "Play written conversations with the models you choose, without the voice and apart from this toy: it learns nothing from them."],
    ["Compare", "What the toy said to the same words with each model, how long it took, and whether it did what was expected."],
    ["Your own", "Write the child's lines, or take them from the talk in this window."],
  ] },
  { title: "Marks", items: [
    ["Flag beside a line", "Marks that line: the toy's, the child's or the brain's note."],
    ["Mark", "Reports this moment, without choosing a line."],
    ["Not sent yet", "Minimise the form to read the conversation. What you wrote stays until you save or discard it, even after a reload."],
    ["What is sent", "Your words, a picture of this window (you can switch it off), the toy's face, the conversation around it, the settings, the child's profile and the last questions to the LLM."],
  ] },
  { title: "Indicators", items: [
    ["Green dot", "Works."], ["Amber square", "Works, but not as usual."], ["Red diamond", "Does not work."],
    ["Red with a ring", "The microphone is on."], ["Press one", "Shows the details."],
  ] },
  ...more,
];
