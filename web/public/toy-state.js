// Save the toy to a file, load one, and go back: the part of the "Memory and
// marks" sheet that both simulators share (ADR 0019). The toy writes and reads
// the file itself (toy/bridge/toy_state.hpp); this is only what a person sees.
import { h } from "./sim-ui/dom.js";
import { STATE } from "./toy-hints.js";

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
 *      fixedDates: this page cannot move dates }
 * Returns { node, opened(): look whether there is a toy to go back to }.
 */
export function statePanel(o) {
  let file = "", undo = false; // what the box asks about: a file, or the toy from before
  const button = (label, hint, run) => h("button", { type: "button", class: "su-button", hint, onclick: run }, label);
  const input = h("input", { type: "file", accept: ".json,application/json", hidden: true, "aria-label": "A saved toy", onchange: chosen });
  const back = button("Undo the last load…", STATE.undo, () => attempt(async () => {
    close();
    const { about } = await ask({ do: "undoable" });
    if (!about) { back.hidden = true; throw new Error("There is nothing to go back to."); }
    undo = true;
    moveLabel.hidden = true;
    head.textContent = "Before the last load: " + who(about);
    inside.textContent = `${contents(about)}. Kept ${when(about)}.`;
    warn.textContent = "The toy will forget everything it knows now, and this cannot be undone. Save it to a file first if you may want it back.";
    replace.textContent = "Bring back the earlier toy";
    reveal();
  }));
  back.hidden = true;
  const head = h("p", { class: "state-who" }), inside = h("p", {}), warn = h("p", {});
  const move = h("input", { type: "checkbox" });
  const replace = button(REPLACE, STATE.replace, () => attempt(async () => {
    if (undo) {
      await ask({ do: "undo" });
      await done("The toy is back as it was before the last load.");
      return;
    }
    await ask({ do: "load", text: file, asIfNow: move.checked });
    await done("Loaded. The toy starts talking with this memory.");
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
    })), " ", button("Load from a file…", STATE.load, () => { input.value = ""; input.click(); }), " ", back, input, found, news, problem);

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
  function close() { found.hidden = true; file = ""; undo = false; }
  function reveal() {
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
    file = text;
    head.textContent = who(about);
    inside.textContent = `${contents(about)}. Saved ${when(about)}.`;
    // Dates still to come would confuse the toy.
    move.checked = about.minutesAgo < 0;
    warn.textContent = "The toy will forget what it knows now. You can go back for seven days.";
    moveLabel.hidden = !!o.fixedDates;
    replace.textContent = REPLACE;
    reveal();
  }
  async function done(message) {
    close();
    o.changed();
    news.textContent = message;
    await look();
  }
  async function look() {
    const { about } = await ask({ do: "undoable" });
    back.hidden = !about;
  }
  return { node, opened: () => void look().catch(() => { back.hidden = true; }) };
}
