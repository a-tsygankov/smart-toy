// The parent app (ADR 0008): a grown-up's view of the toy's storage blobs.
// Edits are kept as a list of operations over what the server last sent, so
// when the toy saved something meanwhile (409), the same edits are applied to
// its newest version and nothing the toy learned is lost.
import {
  ABOUT_FIELDS, addAvoid, bandFor, COLOURS, currentAge, MEMORY_TOPICS, parseFeedback, parseProfile,
  serializeFeedback, serializeProfile, SUM_KINDS, today, validBirthday, WORLDS,
} from "./model.js";
import { setHint } from "/sim-ui/hint.js";
import { Hints } from "/sim-ui/hints.js";
import { PARENT, PARENT_ITEM } from "/toy-hints.js";
import { statePanel } from "/toy-state.js";
import { fileDesk, TALK } from "./toy-file.js";
import { applyOps, forgottenTexts, markKey, memoryKey, opsTouch, setOp } from "./ops.js";

const $ = (id) => document.getElementById(id);
const PROFILE = "brain.profile", FEEDBACK = "brain.feedback";
const REASON_TEXT = {
  too_hard: "too hard", too_easy: "too easy", scary: "scary", rude: "rude", not_funny: "not funny",
  wrong_for_age: "wrong for age", wrong_fact: "wrong fact", other: "other",
};
const TOPIC_TEXT = {
  family: "Family", friends: "Friends", pets: "Pets", likes: "Likes", dislikes: "Dislikes",
  activities: "Activities", plans: "Plans", feelings: "Feelings", other: "Other",
};
const WORLD_TEXT = { real: "Real life", pretend: "Pretend play", story: "A story", dream: "A dream", unsure: "Not sure" };
const GAME_TEXT = {
  riddle: "riddles", number: "guess the number", animal: "guess the animal", song: "songs", tune: "guess the tune", story: "making up a story",
  pretend: "pretend play", eat: "eat it or not", child_riddle: "the child's own riddles",
};

let server = { [PROFILE]: { text: "", updated: "" }, [FEEDBACK]: { text: "", updated: "" } };
let ops = [];
let view = null;
let saving = false;
let build = "";

function el(tag, attrs = {}, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "hint") setHint(e, v);
    else if (k === "class") e.className = v;
    else if (k.startsWith("on")) e.addEventListener(k.slice(2), v);
    else e.setAttribute(k, v);
  }
  for (const k of kids) if (k !== null && k !== undefined) e.append(k instanceof Node ? k : String(k));
  return e;
}

function status(text) { $("status").textContent = text; }

async function api(path, init) {
  const r = await fetch(path, { ...init, credentials: "same-origin", cache: "no-store" });
  if (r.status === 401) { location.href = "/login?next=/parent/"; throw new Error("signed out"); }
  return r;
}

function compute() {
  view = applyOps(ops, {
    profile: parseProfile(server[PROFILE].text),
    feedback: parseFeedback(server[FEEDBACK].text),
  });
}

function dirty() { return ops.length > 0; }

function edit(op) {
  ops = setOp(ops, op);
  compute();
  render({ keepForm: op.t === "field" || op.t === "about" });
}

// ------------------------------------------------------------------ rendering

function renderChild(keepForm) {
  const f = view.profile.fields;
  const form = $("childForm");
  if (!keepForm) {
    for (const name of ["child_name", "toy_name", "colour", "animal", "birthday", "age", "lang"]) form.elements[name].value = f[name] ?? "";
    form.elements.band.value = ["2", "3-4", "5-6", "7-8"].includes(f.band) ? f.band : f.band?.startsWith("9") ? "9-10" : "";
    if (!f.lang) form.elements.lang.value = "ru";
  }
  const now = today();
  const age = currentAge(f, now);
  const auto = bandFor({ ...f, band: "" }, now);
  $("bandAuto").textContent = `By age (now ${auto === "9-10" ? "9–10" : auto.replace("-", "–")})`;
  $("bandNow").textContent = age > 0 ? `The toy thinks the child is ${age}.` : "The age is not known yet: the toy talks as to a 3–4-year-old.";
  const birthday = form.elements.birthday;
  birthday.max = now;
  birthday.setCustomValidity(validBirthday(birthday.value, now) ? "" : "A birthday 1 to 14 years ago, please.");
  $("introduced").textContent = f.introduced === "1" ? "finished" : f.child_name ? "in progress" : "not started";
  $("noToy").hidden = Boolean(server[PROFILE].text);
}

function renderAbout(keepForm) {
  const { about, games } = view.profile;
  if (!keepForm)
    $("aboutForm").replaceChildren(...ABOUT_FIELDS.map((f) => el("label", { hint: f.list ? PARENT_ITEM.aboutList : PARENT_ITEM.about }, f.label,
      el("input", { name: f.id, maxlength: f.list ? 300 : 60, value: about.filter((a) => a.id === f.id).map((a) => a.text).join(", ") }))));
  const most = games.filter((g) => g.times > 0).sort((a, b) => b.times - a.times).slice(0, 5);
  $("games").textContent = most.length ? "Played most: " + most.map((g) => `${GAME_TEXT[g.id] ?? g.id} (${g.times})`).join(", ") + "." : "";
}

function renderTopics() {
  const list = $("avoidList");
  list.replaceChildren(...view.profile.avoid.map((t) =>
    el("li", {}, el("span", {}, t), el("button", { "aria-label": `Remove ${t}`, hint: PARENT_ITEM.avoidRemove, onclick: () => edit({ t: "avoidRemove", v: t }) }, "×"))));
  if (!view.profile.avoid.length) list.append(el("li", { class: "empty dim" }, "No topics yet."));
}

function memoryItem(m) {
  const key = memoryKey(m);
  const concern = m.topic === "concern";
  return el("li", {},
    el("span", { class: "day dim" }, m.day || ""),
    el("span", { class: "text" }, el("span", { class: m.past ? "past" : "" }, m.text), m.past ? el("span", { class: "dim" }, " no longer true") : null),
    concern ? null : Object.assign(
      el("select", { "aria-label": `Is it real: ${m.text}`, hint: PARENT_ITEM.world, onchange: (e) => edit({ t: "world", key, v: e.target.value }) },
        ...WORLDS.map((w) => el("option", { value: w }, WORLD_TEXT[w]))), { value: m.world }),
    concern ? null : el("button", { "aria-pressed": String(m.kept), hint: PARENT_ITEM.keep, onclick: () => edit({ t: "keep", key, v: !m.kept }) }, m.kept ? "Kept ✓" : "Keep"),
    el("button", { hint: PARENT_ITEM.forget, onclick: () => edit({ t: "forget", key }) }, "Forget"));
}

function renderMemories() {
  const mems = view.profile.memories;
  const concerns = mems.filter((m) => m.topic === "concern");
  $("concerns").replaceChildren(...(concerns.length ? [
    el("div", { class: "concern" },
      el("h3", {}, el("span", { hint: PARENT_ITEM.concern }, "Things the child said that a grown-up should look at")),
      el("p", { class: "dim" }, "The toy answered gently and pointed to a trusted grown-up. These are the child's own words; they are never sent to a language model."),
      el("ul", { class: "mems" }, ...concerns.map(memoryItem))),
  ] : []));
  const groups = [];
  for (const topic of [...MEMORY_TOPICS, ...new Set(mems.map((m) => m.topic))]) {
    if (topic === "concern" || groups.some((g) => g.topic === topic)) continue;
    const items = mems.filter((m) => m.topic === topic);
    if (items.length) groups.push({ topic, items });
  }
  $("memoryList").replaceChildren(...groups.map((g) =>
    el("div", { class: "group" }, el("h3", {}, TOPIC_TEXT[g.topic] ?? g.topic), el("ul", { class: "mems" }, ...g.items.slice().reverse().map(memoryItem)))));
  if (!groups.length && !concerns.length) $("memoryList").append(el("p", { class: "dim" }, "Nothing yet. The toy remembers short facts the child tells it, like a pet's name."));
}

function renderPractice() {
  const { on, tellAnswers, hard, months } = view.profile.practice;
  $("practiceOn").checked = on;
  $("tellAnswers").checked = tellAnswers;
  $("practiceMonths").replaceChildren(months.length
    ? el("table", { class: "counts" },
        el("thead", {}, el("tr", {}, ...["Month", "Sums", "Alone", "With help", "Toy told"].map((h) => el("th", { scope: "col" }, h)))),
        el("tbody", {}, ...months.slice().sort((a, b) => b.month.localeCompare(a.month)).map((m) =>
          el("tr", {}, ...[m.month, SUM_KINDS[m.op], m.alone, m.helped, m.told].map((v) => el("td", {}, String(v)))))))
    : el("p", { class: "dim" }, "Nothing yet. Ask the toy: “let's do some sums”."));
  $("practiceSums").replaceChildren(...hard.slice().sort((a, b) => a.due.localeCompare(b.due)).map((h) => {
    const text = h.sum.replace("x", " × ").replace("+", " + ").replace("-", " − ").replace(":", " ÷ ");
    return el("li", {},
      el("span", { class: "text" }, text),
      el("span", { class: "dim" }, h.due <= today() ? "next time they do sums" : `from ${h.due}`),
      el("button", { "aria-label": `Remove ${text}`, hint: PARENT_ITEM.sumForget, onclick: () => edit({ t: "sumForget", key: h.sum }) }, "Remove"));
  }));
  if (!hard.length) $("practiceSums").append(el("li", { class: "dim" }, "No hard sums waiting."));
  $("practiceClear").disabled = !hard.length && !months.length;
}

function renderMarks() {
  const notes = view.feedback.notes.slice().reverse();
  $("markList").replaceChildren(...notes.map((n) => {
    const key = markKey(n);
    const scope = n.child ? `for ${n.child}` : "for the whole family";
    return el("li", { class: n.active ? "" : "off" },
      el("div", { class: "row between" },
        el("b", {}, REASON_TEXT[n.reason] ?? n.reason),
        el("span", { class: "dim" }, `${n.day} · ${scope}${n.band ? " · band " + n.band : ""}`)),
      el("p", { class: "quote" }, `“${n.line}”`),
      n.note ? el("p", {}, "Note: ", n.note) : null,
      n.better ? el("p", {}, "Better: ", el("i", {}, n.better)) : null,
      el("div", { class: "row" },
        el("label", { class: "switch", hint: PARENT_ITEM.applied },
          Object.assign(el("input", { type: "checkbox", onchange: (e) => edit({ t: "markActive", key, v: e.target.checked }) }), { checked: n.active }),
          " Applied"),
        el("button", { hint: PARENT_ITEM.markDelete, onclick: () => edit({ t: "markDelete", key }) }, "Delete")));
  }));
  if (!notes.length) $("markList").append(el("li", { class: "empty dim" }, "No marks yet. Mark a line on the toy's page when it says something wrong for the child."));
}

async function renderHistory() {
  const list = $("historyList");
  list.replaceChildren(el("li", { class: "empty dim" }, "Loading…"));
  try {
    const rows = await (await api("/api/parent/history?limit=100")).json();
    list.replaceChildren(...rows.map((r) => el("li", {},
      el("div", { class: "row between" },
        el("b", {}, r.kind === "mark" ? `Mark: ${REASON_TEXT[r.category] ?? r.category}` : r.kind === "general" ? "General comment" : `Comment${r.category ? ": " + r.category : ""}`),
        el("span", { class: "dim" }, new Date(r.created_at).toLocaleString())),
      r.line ? el("p", { class: "quote" }, `“${r.line}”`) : null,
      r.text ? el("p", {}, r.text) : null,
      r.better ? el("p", {}, "Better: ", el("i", {}, r.better)) : null)));
    if (!rows.length) list.append(el("li", { class: "empty dim" }, "Nothing yet."));
  } catch (e) {
    list.replaceChildren(el("li", { class: "empty error" }, "Could not load the history: " + e.message));
  }
}

function render({ keepForm = false } = {}) {
  renderChild(keepForm);
  renderAbout(keepForm);
  renderTopics();
  renderMemories();
  renderPractice();
  renderMarks();
  $("savebar").hidden = !dirty();
  $("dirtyText").textContent = `${ops.length} unsaved change${ops.length === 1 ? "" : "s"}`;
}

// ------------------------------------------------------------------ load and save

async function load() {
  const state = await (await api("/api/parent/state")).json();
  $("who").textContent = state.user;
  build = state.build;
  for (const key of [PROFILE, FEEDBACK]) server[key] = state.blobs[key] ?? { text: "", updated: "" };
  compute();
  render();
}

async function put(key, text) {
  return api("/api/storage/" + encodeURIComponent(key), {
    method: "PUT",
    body: new TextEncoder().encode(text),
    headers: { "content-type": "application/octet-stream", "x-base-updated": server[key].updated },
  });
}

// Marks and comments took a copy of the memory along: a few of them at a time.
async function forgetCopies(texts) {
  for (let after = 0, more = texts.length > 0; more;) {
    const r = await api("/api/parent/forget", {
      method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify({ texts, after }),
    });
    if (!r.ok) throw new Error(`forgotten by the toy, but not yet in marks and comments (${r.status}): press Save again`);
    ({ after, more } = await r.json());
  }
}

async function save() {
  if (saving || !dirty()) return;
  const form = $("childForm");
  if (!form.reportValidity()) { selectTab("child"); return; }
  saving = true;
  $("save").disabled = true;
  status("Saving…");
  $("conflict").hidden = true;
  const saved = [];
  try {
    for (const key of [PROFILE, FEEDBACK]) {
      if (!opsTouch(ops, key)) continue;
      let merged = false;
      for (let attempt = 0; attempt < 2; attempt++) {
        compute();
        const text = key === PROFILE ? serializeProfile(view.profile) : serializeFeedback(view.feedback);
        const r = await put(key, text);
        if (r.ok) {
          server[key] = { text, updated: (await r.json()).updated };
          saved.push(key);
          break;
        }
        if (r.status !== 409) throw new Error(`the server said ${r.status}`);
        // The toy saved meanwhile: take its version and apply the same edits again.
        const now = await r.json();
        server[key] = { text: now.text, updated: now.updated };
        merged = true;
        if (attempt === 1) {
          $("conflict").textContent = "The toy keeps changing this right now. Your edits are still here: try Save again in a moment.";
          $("conflict").hidden = false;
          throw new Error("conflict");
        }
      }
      if (merged) status("The toy had saved something meanwhile; your changes were applied to its newest version.");
      // What is forgotten must not come back with the toy kept from before an import.
      if (ops.some((op) => op.t === "forget"))
        await api("/api/storage/brain.before_import", { method: "DELETE" });
      if (key === PROFILE) await forgetCopies(forgottenTexts(ops));
      ops = ops.filter((op) => !opsTouch([op], key));
    }
    compute();
    render();
    if (!$("conflict").hidden) return;
    if (!$("status").textContent.startsWith("The toy had")) status("Saved.");
  } catch (e) {
    if (e.message !== "conflict") status("Not saved: " + e.message + ". Your changes are still here.");
  } finally {
    saving = false;
    $("save").disabled = false;
    // Tell an open toy page in this browser to pick up the change.
    if (saved.length) tellToy(saved);
  }
}

// ------------------------------------------------------------------ the toy as a file

const tellToy = (keys) => { try { new BroadcastChannel("smart-toy").postMessage({ type: "settings-changed", keys }); } catch {} };
const toyFile = statePanel({
  fixedDates: true,
  ask: fileDesk({
    build: () => build,
    dirty,
    async read() {
      const r = await api("/api/parent/state");
      if (!r.ok) throw new Error(`The server said ${r.status}.`);
      const all = Object.entries((await r.json()).blobs);
      return { texts: Object.fromEntries(all.map(([k, b]) => [k, b.text])), versions: Object.fromEntries(all.map(([k, b]) => [k, b.updated])) };
    },
    async put(key, text, version) {
      const r = await api("/api/storage/" + encodeURIComponent(key), {
        method: "PUT", body: new TextEncoder().encode(text),
        headers: { "content-type": "application/octet-stream", ...(version === undefined ? {} : { "x-base-updated": version }) },
      });
      if (r.status === 409) throw new Error("The toy has just saved something. Close it, then try again.");
      if (!r.ok) throw new Error(`The server said ${r.status}. Try again.`);
    },
    async remove(key) {
      const r = await api("/api/storage/" + encodeURIComponent(key), { method: "DELETE" });
      if (!r.ok) throw new Error(`The server said ${r.status}. Try again.`);
    },
  }),
  // An open toy page in this browser must not write its old memory over it.
  changed() { tellToy([PROFILE, FEEDBACK, TALK]); load().catch((e) => status("Could not load the toy: " + e.message)); },
});

// ------------------------------------------------------------------ tabs, updates

function selectTab(name) {
  for (const b of document.querySelectorAll("[role=tab]")) b.setAttribute("aria-selected", String(b.dataset.tab === name));
  for (const s of document.querySelectorAll("[data-page]")) s.hidden = s.dataset.page !== name;
  if (name === "history") renderHistory();
  if (name === "memories") toyFile.opened();
}

let waiting = null;
async function registerWorker() {
  if (!("serviceWorker" in navigator)) return;
  const reg = await navigator.serviceWorker.register("/parent/sw.js", { scope: "/parent/" });
  const offer = (w) => { waiting = w; $("update").hidden = false; };
  if (reg.waiting) offer(reg.waiting);
  reg.addEventListener("updatefound", () => {
    const w = reg.installing;
    w?.addEventListener("statechange", () => { if (w.state === "installed" && navigator.serviceWorker.controller) offer(w); });
  });
  // Network-only update checks: on start, back in the foreground and on reconnect.
  const check = () => reg.update().catch(() => {});
  document.addEventListener("visibilitychange", () => { if (document.visibilityState === "visible") check(); });
  addEventListener("online", check);
  let reloading = false;
  navigator.serviceWorker.addEventListener("controllerchange", () => {
    if (reloading) return;
    reloading = true;
    location.reload();
  });
}

function main() {
  $("toyFile").append(toyFile.node);
  // On or off and the language: as chosen in the simulator's settings.
  for (const [where, hint] of Object.entries(PARENT)) setHint(document.querySelector(where), hint);
  new Hints(document.body, "toy.ui");
  for (const b of document.querySelectorAll("[role=tab]")) b.addEventListener("click", () => selectTab(b.dataset.tab));
  const form = $("childForm");
  form.elements.colour.append(...Object.entries(COLOURS).map(([id, name]) => el("option", { value: id }, name)));
  form.addEventListener("input", (e) => {
    const t = e.target;
    if (!t.name) return;
    edit({ t: "field", k: t.name, v: t.name === "age" ? String(Math.max(0, Math.min(14, parseInt(t.value, 10) || 0))) : t.value });
  });
  form.addEventListener("submit", (e) => { e.preventDefault(); save(); });
  $("aboutForm").addEventListener("input", (e) => edit({ t: "about", k: e.target.name, v: e.target.value }));
  $("aboutForm").addEventListener("submit", (e) => { e.preventDefault(); save(); });
  $("avoidForm").addEventListener("submit", (e) => {
    e.preventDefault();
    const v = $("avoidInput").value;
    if (addAvoid(view.profile.avoid, v) !== view.profile.avoid) edit({ t: "avoidAdd", v });
    $("avoidInput").value = "";
  });
  $("practiceOn").addEventListener("change", (e) => edit({ t: "practiceOn", v: e.target.checked }));
  $("tellAnswers").addEventListener("change", (e) => edit({ t: "tellAnswers", v: e.target.checked }));
  $("practiceClear").addEventListener("click", () => edit({ t: "practiceClear" }));
  $("save").addEventListener("click", save);
  $("discard").addEventListener("click", () => { ops = []; compute(); render(); status("Changes discarded."); });
  $("updateNow").addEventListener("click", () => {
    if (dirty() && !confirm("Save or discard your changes first, or they will be lost. Reload anyway?")) return;
    waiting?.postMessage("skip-waiting");
  });
  addEventListener("beforeunload", (e) => { if (dirty()) { e.preventDefault(); e.returnValue = ""; } });
  const net = () => { $("offline").hidden = navigator.onLine; };
  addEventListener("online", net);
  addEventListener("offline", net);
  net();
  load().catch((e) => status("Could not load the toy: " + e.message));
  registerWorker().catch((e) => console.warn("service worker", e));
}

main();
