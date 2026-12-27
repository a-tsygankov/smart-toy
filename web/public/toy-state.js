// Save the toy to a file, load one, and go back: the part of the "Memory and
// marks" sheet that both simulators share (ADR 0019). The toy writes and reads
// the file itself (toy/bridge/toy_state.hpp); this is only what a person sees.
import { h } from "./sim-ui/dom.js";
import { STATE, STAT } from "./toy-hints.js";

export const MAX_BYTES = 900 * 1024; // kMaxStateBytes

const REPLACE = "Replace the toy's memory";

const count = (n, one, many = one + "s") => `${n} ${n === 1 ? one : many}`;

/** "Андрюша and Киса": who a state is about. */
export const who = (a) => [a.child || "a child without a name yet", a.toy].filter(Boolean).join(" and ");

/** What is in a state, in one line. */
export function contents(a) {
  return [count(a.facts, "fact"), count(a.about, "answer") + " about the child", count(a.games, "game") + " played", count(a.marks, "mark")].join(", ");
}

/** When it was saved, by the toy's clock. */
export function when(a) {
  const at = a.at.replace("T", " "), m = a.minutesAgo;
  if (m < 0) return `${at}, which is later than now`;
  const ago = m < 60 ? count(m, "minute") : m < 48 * 60 ? count(Math.floor(m / 60), "hour") : count(Math.floor(m / 1440), "day");
  return `${at}, ${ago} ago`;
}

/** The games by the names the toy counts them under. */
export const GAME_TEXT = {
  riddle: "riddles", number: "guess the number", animal: "guess the animal", song: "songs", tune: "guess the tune", story: "making up a story",
  pretend: "pretend play", eat: "eat it or not", child_riddle: "the child's own riddles", chain: "animal chain", cities: "cities", three: "name three",
  picnic: "I'm going on a picnic", odd: "odd one out", sounds: "words on a sound", twenty: "twenty questions", rule: "the secret rule", spell: "spelling",
};
const TOPIC_TEXT = { likes: "likes", dislikes: "dislikes", activities: "things done", other: "other" };
const most = (list, names) => list.slice(0, 5).map(([id, n]) => `${names[id] ?? id.replaceAll("_", " ")} ${n}`).join(", ") + (list.length > 5 ? `, ${list.length - 5} more` : "");

/** What the toy's memory looks like in numbers: [label, words] (StateDesk::stats). */
export function statRows(s, today) {
  const days = s.since && today ? Math.round((Date.parse(today) - Date.parse(s.since)) / 86400000) : -1;
  const parts = [[s.real, "true now"], [s.over, "over by now"], [s.past, "no longer true"], [s.imagined, "made up in play"], [s.concerns, "for a grown-up"]].filter(([n]) => n);
  const sums = s.sumsAlone + s.sumsHelped + s.sumsTold, played = s.games.reduce((n, [, times]) => n + times, 0);
  return [
    ["Remembers since", s.since ? s.since + (days > 0 ? `, ${count(days, "day")}` : days === 0 ? ", today" : "") : "–"],
    ["Last talk", s.lastTalk ? s.lastTalk.replace("T", " ") : "–"],
    ["Facts", `${s.facts} of ${s.most} it can hold`],
    ["Kinds of facts", parts.map(([n, words]) => `${n} ${words}`).join(", ") || "–"],
    ["Topics", s.topics.length ? most(s.topics, TOPIC_TEXT) : "–"],
    ["New this week", String(s.week)],
    ["Kept by a grown-up", String(s.kept)],
    ["Answers about the child", `${s.about}, in ${s.fields} of ${s.fieldsAll} fields`],
    ["Games", played ? `${played}: ${most(s.games, GAME_TEXT)}` : "–"],
    ["Sums", sums ? `${sums}: ${s.sumsAlone} alone, ${s.sumsHelped} with help, ${s.sumsTold} told. ${s.sumsWaiting} will come back` : "–"],
    ["Marks it learns from", String(s.marks)],
    ["Size", `${(s.bytes / 1024).toFixed(1)} KB`],
  ];
}

/** "toy-Андрюша-2026-12-24.json", with nothing a file system refuses. */
export function fileName(text) {
  const state = JSON.parse(text), line = (state.profile ?? []).find((l) => l.startsWith("child_name=")) ?? "";
  const child = line.slice(11).replace(/[^\p{L}\p{N}]+/gu, "-").replace(/^-+|-+$/g, "").slice(0, 40);
  return ["toy", child, state.at.slice(0, 10)].filter(Boolean).join("-") + ".json";
}

function download(name, text) {
  const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  const a = h("a", { href: url, download: name });
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 60000);
}

/**
 * o: { ask({ do, text, asIfNow }) -> { ok, text, about }: the toy's answer,
 *      changed(): the toy is another one now,
 *      fixedDates: this page cannot move dates,
 *      live: there is a toy here, which can start over and count what it knows }
 * Returns { node, stats: what it knows in numbers, opened(): look whether there is a toy to go back to }.
 */
export function statePanel(o) {
  let file = "", asked = ""; // what the box asks about: "load" (the file), "undo" or "forget"
  const button = (label, hint, run) => h("button", { type: "button", class: "su-button", hint, onclick: run }, label);
  const input = h("input", { type: "file", accept: ".json,application/json", hidden: true, "aria-label": "A saved toy", onchange: chosen });
  const back = button("Bring back the earlier toy…", STATE.undo, () => attempt(async () => {
    close();
    const { about } = await ask({ do: "undoable" });
    if (!about) { back.hidden = true; throw new Error("There is nothing to go back to."); }
    await reveal("undo", "The earlier toy: " + who(about), `${contents(about)}. Kept ${when(about)}.`, "Bring it back");
  }));
  const forget = button("Start over…", STATE.forget, () => attempt(async () => {
    close();
    await reveal("forget", "A toy that knows nobody", "It says hello and asks for a name, as on the first day. Topics to avoid stay.", "Forget everything and start over");
  }));
  back.hidden = true;
  const head = h("p", { class: "state-who" }), inside = h("p", {}), warn = h("p", {});
  const move = h("input", { type: "checkbox" });
  const replace = button(REPLACE, STATE.replace, () => attempt(async () => {
    await ask({ do: asked, ...(asked === "load" ? { text: file, asIfNow: move.checked } : {}) });
    await done({ load: "Loaded. The toy starts talking with this memory.", undo: "The earlier toy is back.", forget: "The toy has started over." }[asked]);
  }));
  const moveLabel = h("label", { hint: STATE.move }, move, " Move all dates, as if it was saved just now");
  const found = h("div", { class: "state-found", role: "group", "aria-label": "What the toy would get" }, head, inside,
    moveLabel, warn, replace, " ", button("Cancel", STATE.cancel, close));
  found.hidden = true;
  const problem = h("p", { class: "state-problem", role: "alert" }), news = h("p", { class: "state-news", role: "status" });
  const node = h("div", { class: "state" },
    h("p", {}, "One file with everything the toy knows: facts, games, dates and marks. It also holds the child's worries, so keep it like a diary."),
    button("Save to a file", STATE.save, () => attempt(async () => {
      const { text } = await ask({ do: "save" });
      download(fileName(text), text);
    })), " ", button("Load from a file…", STATE.load, () => { input.value = ""; input.click(); }), " ", back, " ", o.live ? forget : "", input, found, news, problem);

  async function ask(request) {
    const answer = await o.ask(request);
    if (!answer.ok) throw new Error(answer.text);
    return answer;
  }
  let busy = false;
  async function attempt(job) {
    if (busy) return;
    busy = true;
    problem.textContent = news.textContent = "";
    try { await job(); } catch (e) { problem.textContent = e.message; } finally { busy = false; }
  }
  function close() { found.hidden = true; file = asked = ""; }
  // What would come, what would go, and a button that says what it does.
  async function reveal(what, title, text, label) {
    const { text: now } = await ask({ do: "save" }), { about } = await ask({ do: "look", text: now }).catch(() => ({ about: null })); // an empty toy is no file
    asked = what;
    moveLabel.hidden = what !== "load" || !!o.fixedDates;
    head.textContent = title;
    inside.textContent = text;
    warn.textContent = about ? `This replaces what the toy knows now: ${who(about)}, ${contents(about)}. You can bring that back for seven days.` : "The toy knows nobody yet, so nothing is lost.";
    replace.textContent = label;
    found.hidden = false;
    replace.focus();
    found.scrollIntoView?.({ block: "nearest" });
  }
  function chosen() {
    const f = input.files[0];
    close();
    if (f) void attempt(async () => {
      if (f.size > MAX_BYTES) throw new Error("The file is too big to be a saved toy.");
      await show(await f.text());
    });
  }
  async function show(text) {
    const { about } = await ask({ do: "look", text });
    // Dates still to come would confuse the toy.
    move.checked = about.minutesAgo < 0;
    await reveal("load", who(about), `${contents(about)}. Saved ${when(about)}.`, REPLACE);
    file = text;
  }
  async function done(message) {
    close();
    o.changed();
    news.textContent = message;
    await look();
    if (!back.hidden) news.textContent += " The one before can be brought back for seven days.";
  }
  const stats = h("dl", { class: "known" });
  async function look() {
    if (o.live) {
      const { about: s } = await ask({ do: "stats" }), d = new Date();
      stats.replaceChildren(...statRows(s, new Date(d - d.getTimezoneOffset() * 60000).toISOString().slice(0, 10))
        .flatMap(([k, v]) => [h("dt", {}, h("span", { hint: STAT[k] }, k)), h("dd", {}, v)]));
    }
    const { about } = await ask({ do: "undoable" });
    back.hidden = !about;
  }
  return { node, stats, opened: () => void look().catch(() => { back.hidden = true; }) };
}
