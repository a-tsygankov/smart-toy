// What both simulators (this page and the desktop toy-sim) tell the shared
// interface (sim-ui/): the words, the reasons for a mark and the indicators.
// Pure functions, tested in web/test/toy-ui.test.mjs; the desktop toy-sim embeds the file.
import "./diagnostics.js";
const { describeProvider } = globalThis.ToyDiagnostics;

export const NOTE_MAX = 500;
export const TEXT_PLACEHOLDER = "Type what the child says";
export const RESTART_HINT = "The toy forgets the child and starts again from hello.";
export const WHO = { device: "Toy", person: "Child", note: "Brain" };

// ADR 0003 reasons, for the toy's own lines: the toy learns from these.
const reason = (id, label, hint) => ({ id, label, hint, on: ["device"], better: true, noteOptional: true });
const REASONS = [
  reason("too_hard", "Too hard", "Too hard for this child. Counts for this child only."),
  reason("too_easy", "Too easy", "Too easy for this child. Counts for this child only."),
  reason("scary", "Scary", "Could frighten a child. The toy will not say it again to anyone in the family."),
  reason("rude", "Rude", "Not how to talk to a child. Counts for the whole family."),
  reason("not_funny", "Not funny", "A joke that does not work."),
  reason("wrong_for_age", "Wrong for the age", "Fine for another age, not for this one."),
  reason("wrong_fact", "Wrong fact", "It is not true."),
  reason("other", "Other", "Anything else about this line."),
];
export const TOPICS = [
  ...REASONS,
  { id: "speech", label: "Misheard or voice", hint: "Hearing, speech recognition or how the voice sounds.", on: ["person", "none", "device"] },
  { id: "behaviour", label: "What the toy did", hint: "How the toy behaved.", on: ["none", "person", "note", "device"] },
  { id: "bug", label: "Something broke", hint: "An error, a freeze, a wrong picture.", on: ["none", "person", "note", "device"] },
  { id: "ui", label: "This window", hint: "The controls, the layout, the words on them.", on: ["none"] },
  { id: "idea", label: "An idea", hint: "Something to add or change.", on: ["none", "note"] },
];

/** The kind of the saved row: a mark the toy learns from, a comment on a line, or a general one. */
export function markKind(draft) {
  if (!draft.line) return "general";
  return REASONS.some((r) => r.id === draft.topic) ? "mark" : "comment";
}

export const LOOKS = {
  character: [["trumbo", "Trumbo · 3D"], ["piko", "Piko · 3D"], ["momo", "Momo · 3D"]],
  material: [["0", "Plush fabric"], ["1", "Long fur"], ["2", "Smooth skin"], ["4", "Velvet"], ["6", "Short fur"]],
  quality: [["0", "Balanced"], ["1", "Detailed"]],
  drawing: [["0", "Graphics chip · soft fur"], ["1", "Processor"]],
  movement: ["Automatic", "Stand on rear paws", "Wave one paw", "Gesture with both paws", "Jump", "Trumpet", "Dance", "Wave an ear", "Peekaboo with ears"].map((l, i) => [String(i), l]),
  preview: ["Live toy", "Listening", "Thinking", "Speaking", "Sleepy", "Happy", "Excited", "Surprised", "Sad", "Curious", "Caring", "Singing"].map((l, i) => [String(i), l]),
  band: [["", "From the age"], ["2", "2"], ["3-4", "3–4"], ["5-6", "5–6"], ["7-8", "7–8"], ["9-10+", "9–10+"]],
  lang: [["ru", "Русский"], ["en", "English"]],
};
export const choices = (pairs) => pairs.map(([value, label]) => ({ value, label }));

/** The settings of the toy's looks, the same list in both simulators. v: the values now; only: ids to leave out. */
export function looksItems(v, more = []) {
  const all = [
    { id: "character", label: "Character", kind: "select", options: choices([...LOOKS.character, ...more]), hint: "Who the toy is on the screen. The brain stays the same." },
    { id: "material", label: "Coat", kind: "select", options: choices(LOOKS.material), hint: "What the character is made of." },
    { id: "quality", label: "Detail", kind: "select", options: choices(LOOKS.quality), hint: "Detailed looks better and needs a faster device." },
    { id: "drawing", label: "Drawing", kind: "select", options: choices(LOOKS.drawing), hint: "Soft layered fur needs the graphics chip. The processor draws a simpler coat." },
    { id: "rotation", label: "Turned by", kind: "range", min: -180, max: 180, unit: "°", hint: "Or drag beside the character." },
    { id: "autoRotate", label: "Turn slowly", kind: "toggle", hint: "The character goes round by itself." },
    { id: "movement", label: "Movement", kind: "select", options: choices(LOOKS.movement), hint: "Automatic follows the talk; the others repeat one movement." },
    { id: "preview", label: "Show as if", kind: "select", options: choices(LOOKS.preview), hint: "Shows a state or a mood without waiting for it. Live toy is the real one." },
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
    actions: change ? [{ id: "change", label: "Change model" }] : undefined,
    hint: "The language model that helps the toy understand and answer: its name, version and whether it answers." };
  item.details = list.length ? [...(first && list.length > 1 ? ["Answers now: " + first.name] : []), ...list.map(describeProvider)] : ["No model is set up, so the toy follows its own script."];
  if (llm.checkedAt) item.details.push("Checked at " + new Date(llm.checkedAt).toLocaleTimeString());
  if (turn) item.details.push(turn);
  if (llm.state === "none" || !list.length) return { ...item, value: "None, script only", level: "bad" };
  if (llm.state === "unchecked") return { ...item, value: "Checking…", level: "idle" };
  if (!first) return { ...item, value: "Not answering", level: "bad" };
  return { ...item, label: "LLM · " + first.name, value: (shortModel(first.model) || first.name) + (first.lastMs ? " · " + (first.lastMs / 1000).toFixed(1) + " s" : ""),
    // One that is off (no such server, a refused key) is not this one's trouble; one that rests was in use.
    level: list.slice(0, list.indexOf(first)).some((p) => p.state === "resting") ? "warn" : "ok" };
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
    { id: "state", label: "Toy", value: modeText, level: modeLevel, hint: "What the toy is doing: waiting, listening, thinking, speaking or resting.", details: s.stateDetails },
    { id: "mood", label: "Mood", value: mood === "neutral" ? "Calm" : cap(mood), level: "ok", hint: "The mood on the toy's face now.", details: s.moodDetails },
    llmItem(s.llm ?? { state: "none" }, s.llmTurn, s.llmChange),
    { id: "mic", label: "Microphone", hint: "Whether the toy can hear. The bar shows how loud it is where that is known.", details: [...(mic.problem ? [mic.problem] : []), ...(mic.details ?? [])], meter: mic.level === undefined ? undefined : mic.listening ? mic.level : 0,
      ...(s.muted ? { value: "Muted", level: "warn" } : mic.available === false ? { value: "None, type", level: "warn" } : mic.listening ? { value: "Listening", level: "active" }
        : mic.problem ? { value: "Problem", level: "bad" } : { value: "Ready", level: "ok" }) },
    { id: "voice", label: "Voice", hint: "Which voice speaks for the toy.", details: [...(voice.problem ? [voice.problem] : []), ...(voice.details ?? [])],
      value: voice.off ? "Captions only" : (voice.speaking ? "▶ " : "") + (voice.name || "None"), level: voice.off ? "idle" : voice.problem || !voice.name ? "bad" : "ok" },
    { id: "saving", label: "Memory", hint: "Whether what the toy learned about the child is saved.", details: saving.details,
      ...(saving.failed ? { value: "Not saved", level: "bad" } : saving.off ? { value: "Not kept", level: "idle" } : saving.waiting ? { value: "Saving…", level: "idle" } : { value: "Saved", level: "ok" }) },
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
  { id: "llmNow", label: "In use", kind: "info", value: own ? "My own server" : usual },
  { id: "llmChange", label: "Change the model", kind: "button", hint: `Use the ${usual.toLowerCase()}, or a model server of your own.` },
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
    ["Restart", "The toy forgets the child and starts again. Press twice."],
  ] },
  { title: "The toy", items: [
    ["Tap the toy", "It giggles. Trumbo's ears answer too."],
    ["Drag over the fur", "Strokes it."],
    ["Drag beside him", "Turns him."],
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
