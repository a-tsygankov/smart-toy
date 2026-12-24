import { h, icon, keep } from "./dom.js";
import type { Hint } from "./hint.js";
import { LAB, side } from "./hint-words.js";
import { batches, byConversation, columns, comparable, conversation, conversations, isRecord, overview, ownScenario, readStories, seconds, later, passed, sideBySide, storyDays, storyFile } from "./runs.js";
import type { Column, OffStory, RunHead, RunModel, RunOff, RunPlan, RunRecord, RunTurn, Scenario } from "./runs.js";

/** What the simulator does for the panel. A rejection's message is shown. */
export interface ScenarioHost {
  models(): Promise<{ models: RunModel[]; problems: string[] }>;
  start(plan: RunPlan): Promise<void>;
  stop(): void;
  /** How a held run goes on; `text` with "own". */
  decide(choice: { choice: "go on" | "written" | "own" | "again"; text?: string }): Promise<void>;
  /** Holds the run after the line that is being played. */
  look(): void;
  runs(): Promise<RunHead[]>;
  run(id: string): Promise<RunRecord>;
  keep(record: RunRecord): Promise<void>;
  forget(id: string): Promise<void>;
}

export interface ScenarioPanelOptions {
  storageKey: string;
  host: ScenarioHost;
  groups: { id: string; title: string }[];
  scenarios: Scenario[];
  /** What a conversation is about, by its id, where there is more than its `about`. */
  abouts?: Record<string, Hint>;
  /** Choices beside the providers' models: the device's own order, no model. */
  special: { id: string; label: string; hint: Hint }[];
  langs: { value: string; label: string }[];
  person: string;  // who talks: "Child"
  device: string;  // who answers: "Toy"
  /** The person's lines of the conversation on the screen now, oldest first. */
  conversation(): { lang: string; lines: string[] };
  /** The profile of a written conversation in which the device knows the person. */
  knownProfile(lang: string): Record<string, unknown>;
  /** Shown under the form for a scenario of one's own. */
  ownHint: string;
  /** Where the format of a story file is described. */
  storyFormat: string;
}

/** What the simulator tells while scenarios run. */
export type RunEvent =
  | { ev: "start"; batch: string; total: number }
  | { ev: "run"; index: number; scenario: string; title: string; llm: string; attempt: number }
  | { ev: "turn"; index: number; turn: RunTurn }
  /** The run waits for decide(). written: the story's own answer, or "". */
  | { ev: "off"; index: number; turn: { n: number; at: string; child: string; toy: string }; why: string[]; written: string }
  | { ev: "result"; index: number; record: RunRecord }
  | { ev: "done"; stopped: boolean }
  /** Where the runs are kept. changed: the list is another now. */
  | { ev: "runs"; changed: boolean; note: string };

const shortName = (id: string): string => id.replace(/^([^/]+)\/(?:.*\/)?/, "$1 · ").replace(/:free$|\.gguf$/i, "");
const when = (iso: string): string => { const d = new Date(iso); return isNaN(+d) ? iso : d.toLocaleString(undefined, { day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" }); };
const message = (e: unknown): string => (e instanceof Error ? e.message : String(e));

function download(name: string, text: string): void {
  const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  h("a", { href: url, download: name }).click();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}

const LOOK = "Pause after this line";
const clock = (at: string): string => { const d = new Date(at); return isNaN(+d) ? at : d.toLocaleString(undefined, { weekday: "short", day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" }); };
const DID: Record<string, string> = { written: "the story's answer took its place", own: "replaced by hand", again: "asked again, then fine", "went on": "went on as it was" };
const left = (o: RunOff): string => `Off the story, ${DID[o.did] ?? o.did}${o.again && o.did !== "again" ? `, asked again ${o.again === 1 ? "once" : o.again + " times"}` : ""}`;

/** The sheet where written conversations are chosen, played to language models, and compared. */
export class ScenarioPanel {
  readonly node: HTMLElement;
  private readonly runPage = h("div", { class: "su-lab-page" });
  private readonly resultPage = h("div", { class: "su-lab-page" });
  private readonly tabs: [HTMLButtonElement, HTMLButtonElement];
  private readonly list = h("div", {});
  private readonly modelBox = h("div", {});
  private readonly go = h("button", { type: "button", class: "su-button su-primary", hint: LAB.run, onclick: () => void this.run() }, "Run");
  private readonly plan = h("p", { class: "su-small", role: "status", hint: LAB.plan });
  private readonly progress = h("div", { class: "su-lab-progress", hidden: true });
  private readonly problem = h("p", { class: "su-problem", role: "alert" });
  private readonly batchBox = h("div", { class: "su-lab-batches" });
  private readonly place = h("p", { class: "su-small", role: "status" });
  private readonly which = h("select", { "aria-label": "Conversation to compare", onchange: () => this.drawResults() });
  private readonly table = h("div", {});
  private readonly detail = h("div", {});
  private readonly own: Scenario[];
  private readonly picked: Set<string>;
  private readonly models: Set<string>;
  private available: RunModel[] | null = null;
  private asking = false;
  private repeat = 1;
  private everyTurn = false;
  private patient = false;
  private offStory: OffStory = "mark";
  private running = false;
  private heads: RunHead[] = [];
  private readonly records = new Map<string, RunRecord>();
  private readonly unsaved = new Set<string>();
  private readonly saving = new Set<Promise<void>>();
  private readonly shown = new Set<string>();  // batches being compared
  private opened_ = "";  // the conversation shown line by line
  private onlyDifferent = false;
  private readonly held = h("div", { class: "su-lab-held", role: "group", "aria-label": "The run waits" });
  private batch = "";
  private total = 0;
  private live: HTMLElement | null = null;
  private drawn = 0;

  constructor(private readonly o: ScenarioPanelOptions) {
    this.own = this.stored<Scenario[]>("own", []).filter((s) => Array.isArray(s?.turns));
    this.picked = new Set(this.stored<string[]>("picked", o.scenarios.slice(0, 1).map((s) => s.id)));
    this.models = new Set(this.stored<string[]>("models", []));
    const tab = (label: string, results: boolean) => h("button", { type: "button", role: "tab", hint: results ? LAB.tabCompare : LAB.tabRun, onclick: () => this.show(results) }, label);
    this.tabs = [tab("Run", false), tab("Compare", true)];
    this.node = h("div", { class: "su-lab" }, h("div", { class: "su-tabs", role: "tablist" }, ...this.tabs), this.problem, this.runPage, this.resultPage);

    const number = h("select", { id: "su-lab-repeat" }, ...[1, 3, 5].map((n) => h("option", { value: String(n) }, n === 1 ? "Once" : `${n} times`)));
    number.addEventListener("change", () => { this.repeat = Number(number.value); this.count(); });
    const off = h("select", { id: "su-lab-off" }, ...([["mark", "Mark it, go on"], ["written", "Use the story's answer"], ["ask", "Stop and ask me"]] as const).map(([value, label]) => h("option", { value }, label)));
    off.addEventListener("change", () => { this.offStory = off.value as OffStory; });
    const toggle = (label: string, hint: Hint, set: (on: boolean) => void) => {
      const box = h("input", { type: "checkbox", role: "switch", onchange: () => { set(box.checked); this.count(); } });
      return h("label", { class: "su-toggle", hint }, h("span", {}, label), box);
    };
    this.runPage.append(
      h("div", { class: "su-lab-two" },
        h("section", {}, h("h3", {}, h("span", { hint: LAB.conversations }, "Conversations")), this.list, this.ownForm()),
        h("section", {}, h("h3", {}, h("span", { hint: LAB.models }, "Models")), this.modelBox, h("h3", {}, h("span", { hint: LAB.how }, "How")),
          h("label", { class: "su-toggle", for: "su-lab-repeat", hint: LAB.repeat }, h("span", {}, "Play each"), number),
          h("label", { class: "su-toggle", for: "su-lab-off", hint: LAB.offStory }, h("span", {}, "When the toy leaves the story"), off),
          toggle("Ask the model every line", LAB.everyTurn, (on) => { this.everyTurn = on; }),
          toggle("Wait for slow models", LAB.patient, (on) => { this.patient = on; }))),
      h("div", { class: "su-lab-go" }, this.go, this.plan), this.progress);

    const file = h("input", { type: "file", accept: "application/json,.json", hidden: true });
    file.addEventListener("change", () => { void this.open(file.files?.[0]); file.value = ""; });
    const different = h("input", { type: "checkbox", role: "switch", onchange: () => { this.onlyDifferent = different.checked; void this.drawDetail(); } });
    this.resultPage.append(
      h("div", { class: "su-row" },
        h("button", { type: "button", class: "su-button", hint: LAB.save, onclick: () => void this.save() }, "Save to a file"),
        h("button", { type: "button", class: "su-button", hint: LAB.open, onclick: () => file.click() }, "Open a file"), file),
      this.place, h("label", { class: "su-toggle", hint: LAB.which }, h("span", {}, "Conversation"), this.which),
      this.batchBox, this.table, h("label", { class: "su-toggle su-lab-different", hint: LAB.different }, h("span", {}, "Only lines where they differ"), different), this.detail);
    this.drawList();
    this.drawModels();
    this.show(false);
  }

  /** The sheet was opened: what may have changed is read again. */
  opened(): void {
    if (!this.available) void this.askModels();
    void this.load();
  }

  event(e: RunEvent): void {
    if (e.ev === "start") {
      this.batch = e.batch;
      this.total = e.total;
      this.progress.hidden = false;
      this.progress.replaceChildren(h("progress", { max: e.total, value: 0 }), h("p", { role: "status" }), h("ol", { class: "su-lab-live" }), this.held,
        h("button", { type: "button", class: "su-button", hint: LAB.look, onclick: (ev: Event) => { (ev.target as HTMLButtonElement).textContent = "Pausing after this line…"; this.o.host.look(); } }, LOOK));
      this.held.replaceChildren();
      this.live = this.progress.querySelector("ol");
    } else if (e.ev === "run") {
      this.progress.querySelector("progress")!.value = e.index;
      this.progress.querySelector("p")!.textContent = `${e.index + 1} of ${this.total}: ${e.title}, ${this.label(e.llm)}${this.repeat > 1 ? `, try ${e.attempt}` : ""}`;
      this.live?.replaceChildren();
    } else if (e.ev === "off") {
      this.hold(e);
    } else if (e.ev === "turn") {
      this.held.replaceChildren();
      this.live?.append(h("li", {}, this.wake(e.turn, true), h("p", {}, h("b", {}, this.o.person + ": "), e.turn.silence ? "(silence)" : e.turn.child || "(a sound)"), this.answer(e.turn, null)));
      this.live?.lastElementChild?.scrollIntoView({ block: "nearest" });
    } else if (e.ev === "result") {
      const r = e.record;
      this.records.set(r.head.id, r);
      this.heads = [r.head, ...this.heads.filter((x) => x.id !== r.head.id)];
      const saved = this.o.host.keep(r).catch((error) => { this.unsaved.add(r.head.id); this.problem.textContent = `“${r.head.scenario.title}” was not saved: ${message(error)}. Use Save to a file to keep it.`; });
      this.saving.add(saved);
      void saved.finally(() => this.saving.delete(saved));
    } else if (e.ev === "runs") {
      this.place.textContent = e.note;
      if (e.changed && !this.running) void this.load();
    } else if (e.ev === "done") {
      this.over();
      if (!this.heads.some((r) => r.batch === this.batch)) return;
      this.shown.clear();
      this.shown.add(this.batch);
      this.opened_ = this.which.value = "";
      this.show(true);
      this.drawResults();
    }
  }

  /** The simulator went away in the middle of a run. */
  lost(): void { if (this.running) { this.over(); this.problem.textContent = "The simulator stopped before the end. What was finished is kept."; } }

  get busy(): boolean { return this.running; }

  // ---------------------------------------------------------------- running

  /** A reply the story cannot go on from, or one a person wants to look at. */
  private hold(e: Extract<RunEvent, { ev: "off" }>): void {
    const pause = this.progress.querySelector<HTMLButtonElement>(":scope > button");
    if (pause) pause.textContent = LOOK;
    const text = h("textarea", { rows: 2, "aria-label": `What the ${this.o.device.toLowerCase()} should have said`, placeholder: `What the ${this.o.device.toLowerCase()} should have said`, hint: LAB.useOwn });
    const problem = h("p", { class: "su-problem", role: "alert" });
    const choose = (label: string, hint: Hint, choice: "go on" | "written" | "own" | "again", main = false) => h("button", { type: "button", class: main ? "su-button su-primary" : "su-button", hint, onclick: () => {
      this.o.host.decide({ choice, ...(choice === "own" ? { text: text.value } : {}) }).then(() => this.held.replaceChildren(), (error) => { problem.textContent = message(error); });
    } }, label);
    this.held.replaceChildren(
      h("h4", {}, e.why.length ? "Off the story" : "Paused"),
      h("p", {}, h("b", {}, this.o.person + ": "), e.turn.child || "(silence)"), h("p", {}, h("b", {}, this.o.device + ": "), e.turn.toy || h("i", {}, "(says nothing)")),
      ...e.why.map((w) => h("small", { class: "su-lab-check", "data-ok": "false" }, "✗ " + w)),
      e.written ? h("p", {}, h("b", {}, "The story's answer: "), e.written) : "",
      h("div", { class: "su-row" }, e.written ? choose("Use the story's answer", LAB.useWritten, "written", true) : "", choose("Go on as it is", LAB.goOn, "go on", !e.written), choose("Ask the model again", LAB.again, "again")),
      text, h("div", { class: "su-row" }, choose("Say this instead", LAB.useOwn, "own")), problem);
    this.held.scrollIntoView({ block: "nearest" });
  }

  /** The time before a line, and what it did to the memory. */
  private wake(t: RunTurn, live: boolean): HTMLElement | string {
    const w = t.wakes;
    if (!w) return "";
    return h("div", { class: "su-lab-wake" }, live ? h("b", {}, `${clock(t.at ?? "")}, ${later(w.away)}`) : "", h("small", {}, h("span", { tabindex: -1, hint: LAB.passed }, passed(w).join(". ") + ".")),
      w.toy ? h("p", {}, live ? h("b", {}, this.o.device + ": ") : "", w.toy) : "");
  }

  private over(): void {
    this.running = false;
    this.alone();
    this.progress.hidden = true;
    this.go.disabled = false;
    this.count();
  }

  /** Plays what is ticked, or only this one. */
  private async run(only?: Scenario): Promise<void> {
    if (this.running) {
      this.o.host.stop();
      this.go.textContent = "Stopping…";
      this.go.disabled = true;
      return;
    }
    const plan = { ...this.wanted(), ...(only ? { scenarios: [only] } : {}) };
    if (!plan.models.length) { this.problem.textContent = "Choose a model first."; this.problem.scrollIntoView({ block: "nearest" }); return; }
    this.problem.textContent = "";
    this.running = true;
    this.alone();
    this.go.textContent = "Stop";
    try { await this.o.host.start(plan); }
    catch (e) { this.over(); this.problem.textContent = message(e); }
  }

  /** One run at a time: the stories' own buttons wait for its end. */
  private alone(): void { for (const b of this.list.querySelectorAll<HTMLButtonElement>(".su-lab-forward")) b.disabled = this.running; }

  private wanted(): RunPlan {
    const all = [...this.o.scenarios, ...this.own];
    return {
      scenarios: all.filter((s) => this.picked.has(s.id)),
      models: [...this.o.special.filter((s) => this.models.has(s.id)).map((s) => ({ provider: s.id, model: "" })),
        ...(this.available ?? []).filter((m) => this.models.has(m.id)).map((m) => ({ provider: m.provider, model: m.model }))],
      repeat: this.repeat, everyTurn: this.everyTurn, patient: this.patient, offStory: this.offStory,
    };
  }

  private count(): void {
    keep.set(this.o.storageKey + ".picked", JSON.stringify([...this.picked]));
    keep.set(this.o.storageKey + ".models", JSON.stringify([...this.models]));
    if (this.running) return;
    const p = this.wanted(), once = p.models.filter((m) => m.provider === "script").length; // without a model it is the same every time
    const talks = p.scenarios.length * ((p.models.length - once) * p.repeat + once);
    const lines = p.scenarios.reduce((n, s) => n + s.turns.filter((t) => t.child).length, 0) * p.models.filter((m) => m.provider !== "script").length * p.repeat;
    this.go.textContent = "Run";
    this.go.disabled = !talks;
    this.plan.textContent = !p.scenarios.length ? "Choose a conversation." : !p.models.length ? "Choose a model." : `${talks} ${talks === 1 ? "talk" : "talks"}, at most ${lines} questions to models.`;
  }

  private async askModels(): Promise<void> {
    if (this.asking) return;
    this.asking = true;
    this.drawModels();
    let problems: string[] = [];
    try {
      const got = await this.o.host.models();
      this.available = got.models;
      problems = got.problems;
      if (!this.models.size) {
        for (const m of got.models) if (m.first) this.models.add(m.id);
        this.models.add("script");
      }
    } catch (e) { problems = [message(e)]; }
    this.asking = false;
    this.drawModels(problems);
  }

  private drawModels(problems: string[] = []): void {
    const box = (id: string, label: string, hint: Hint) => h("label", { class: "su-pick", hint },
      h("input", { type: "checkbox", checked: this.models.has(id), onchange: (e: Event) => { if ((e.target as HTMLInputElement).checked) this.models.add(id); else this.models.delete(id); this.count(); } }), h("span", {}, label));
    const providers = [...new Set((this.available ?? []).map((m) => m.provider))];
    this.modelBox.replaceChildren(...this.o.special.map((s) => box(s.id, s.label, s.hint)),
      ...providers.map((p) => {
        const of = this.available!.filter((m) => m.provider === p), front = of.filter((m) => m.first || this.models.has(m.id)), more = of.filter((m) => !front.includes(m));
        return h("div", { class: "su-lab-provider" }, h("h4", {}, h("span", { hint: LAB.provider }, p)), ...front.map((m) => box(m.id, m.model, LAB.model)),
          more.length ? h("details", {}, h("summary", { hint: LAB.more }, `${more.length} more`), ...more.map((m) => box(m.id, m.model, LAB.model))) : "");
      }),
      this.asking ? h("p", { class: "su-small" }, "Asking the providers which models they have…") : "",
      ...problems.map((p) => h("p", { class: "su-small" }, "Not available: " + p)),
      this.asking || !this.available && !problems.length ? "" : h("button", { type: "button", class: "su-button", hint: LAB.askAgain, onclick: () => void this.askModels() }, "Ask again"));
    this.count();
  }

  private drawList(): void {
    const groups = [...this.o.groups.map((g) => ({ ...g, of: this.o.scenarios.filter((s) => s.group === g.id) })), { id: "own", title: "Your own", of: this.own }];
    this.list.replaceChildren(...groups.filter((g) => g.of.length).map((g) => {
      const all = h("input", { type: "checkbox", "aria-label": `All of ${g.title}` });
      const state = () => { const n = g.of.filter((s) => this.picked.has(s.id)).length; all.checked = n === g.of.length; all.indeterminate = n > 0 && n < g.of.length; };
      const boxes = g.of.map((s) => {
        const box = h("input", { type: "checkbox", checked: this.picked.has(s.id), onchange: () => { if (box.checked) this.picked.add(s.id); else this.picked.delete(s.id); state(); this.count(); } });
        const node = h("div", { class: "su-lab-scenario" },
          h("label", { class: "su-pick", hint: this.o.abouts?.[s.id] ?? s.about }, box, h("span", {}, s.title, h("small", {}, `${s.lang.toUpperCase()}, ${s.turns.length} ${s.turns.length === 1 ? "line" : "lines"}${storyDays(s) ? ` over ${storyDays(s)} days` : ""}`))),
          storyDays(s) ? h("button", { type: "button", class: "su-button su-lab-forward", disabled: this.running, "aria-label": `Fast-forward ${s.title}`, hint: LAB.forward, onclick: () => void this.run(s) }, "Fast-forward") : "",
          h("details", {}, h("summary", { "aria-label": `Read ${s.title}`, hint: LAB.read }, "Read"), s.about ? h("p", {}, s.about) : "",
            h("ol", {}, ...s.turns.map((t) => h("li", {}, t.at ? h("small", {}, clock(t.at)) : "", t.silence ? "(silence)" : t.child || "(a sound without words)", t.note ? h("small", {}, t.note) : ""))),
            h("div", { class: "su-row" }, h("button", { type: "button", class: "su-button", hint: LAB.saveStory, onclick: () => download(`${s.id}.json`, storyFile(s)) }, "Save as a file"),
            g.id === "own" ? h("button", { type: "button", class: "su-button", hint: LAB.removeOwn, onclick: () => { this.own.splice(this.own.indexOf(s), 1); this.picked.delete(s.id); this.storeOwn(); } }, "Delete") : "")));
        return { box, s, node };
      });
      all.addEventListener("change", () => { for (const b of boxes) { b.box.checked = all.checked; if (all.checked) this.picked.add(b.s.id); else this.picked.delete(b.s.id); } state(); this.count(); });
      state();
      return h("fieldset", { class: "su-lab-group" }, h("legend", {}, h("label", { class: "su-pick", hint: LAB.all }, all, h("span", {}, g.title))), ...boxes.map((b) => b.node));
    }));
    this.count();
  }

  private ownForm(): HTMLElement {
    const title = h("input", { type: "text", maxlength: 80, placeholder: "Name", hint: LAB.ownName }), text = h("textarea", { rows: 5, placeholder: `One line for each thing the ${this.o.person.toLowerCase()} says. (silence) is a pause.`, hint: LAB.ownText });
    const lang = h("select", { "aria-label": "Language", hint: LAB.ownLang }, ...this.o.langs.map((l) => h("option", { value: l.value }, l.label)));
    const known = h("input", { type: "checkbox", role: "switch" }), problem = h("p", { class: "su-problem", role: "alert" });
    title.setAttribute("aria-label", "Name of the conversation");
    text.setAttribute("aria-label", "What is said");
    const file = h("input", { type: "file", accept: "application/json,.json", hidden: true });
    file.addEventListener("change", () => { void this.addFile(file.files?.[0]); file.value = ""; });
    return h("div", {}, h("div", { class: "su-row" }, h("button", { type: "button", class: "su-button", hint: LAB.openStory, onclick: () => file.click() }, "Open a story file"), h("a", { class: "su-lab-format", href: this.o.storyFormat, target: "_blank", rel: "noopener" }, "How to write one"), file),
      h("details", { class: "su-lab-own" }, h("summary", { hint: LAB.own }, icon("plus"), "Write your own"),
      h("button", { type: "button", class: "su-button", hint: LAB.take, onclick: () => {
        const c = this.o.conversation();
        if (!c.lines.length) { problem.textContent = "Nothing was said in this window yet."; return; }
        problem.textContent = "";
        text.value = c.lines.join("\n");
        lang.value = c.lang;
      } }, "Take the talk from this window"),
      title, text, lang,
      h("label", { class: "su-toggle", hint: LAB.known }, h("span", {}, `The ${this.o.device.toLowerCase()} knows the ${this.o.person.toLowerCase()} already`), known),
      h("p", { class: "su-small" }, this.o.ownHint), problem,
      h("button", { type: "button", class: "su-button su-primary", hint: LAB.add, onclick: () => {
        const s = ownScenario("own-" + Date.now().toString(36), title.value, lang.value, text.value, known.checked ? this.o.knownProfile(lang.value) : undefined);
        if (!s) { problem.textContent = "Write at least one line."; return; }
        problem.textContent = "";
        this.own.push(s);
        this.picked.add(s.id);
        title.value = text.value = "";
        this.storeOwn();
      } }, "Add it")));
  }

  /** Stories from a file join the list under Your own; one with the same id takes the earlier one's place. */
  private async addFile(file?: File): Promise<void> {
    if (!file) return;
    this.problem.textContent = "";
    try {
      if (file.size > 1024 * 1024) throw new Error("The file is too big to be a story.");
      for (const s of readStories(await file.text())) {
        const id = this.o.scenarios.some((b) => b.id === s.id) ? `own-${s.id}`.slice(0, 80) : s.id, had = this.own.findIndex((o) => o.id === id);
        this.own.splice(had < 0 ? this.own.length : had, had < 0 ? 0 : 1, { ...s, id, group: "own" });
        this.picked.add(id);
      }
      this.storeOwn();
    } catch (e) { this.problem.textContent = message(e); this.problem.scrollIntoView({ block: "nearest" }); }
  }

  private storeOwn(): void {
    if (!keep.set(this.o.storageKey + ".own", JSON.stringify(this.own))) this.problem.textContent = "This browser has no room to keep your own conversations. They stay until you close the page.";
    this.drawList();
  }

  private stored<T>(name: string, fallback: T): T {
    try { const v = JSON.parse(keep.get(`${this.o.storageKey}.${name}`) ?? "null"); return Array.isArray(v) ? v as T : fallback; } catch { return fallback; }
  }

  // ---------------------------------------------------------------- comparing

  private show(results: boolean): void {
    this.runPage.hidden = results;
    this.resultPage.hidden = !results;
    this.tabs.forEach((t, i) => t.setAttribute("aria-selected", String((i === 1) === results)));
    this.node.scrollIntoView({ block: "start" });
  }

  private async load(): Promise<void> {
    try {
      await Promise.all(this.saving);
      const list = await this.o.host.runs(), had = new Set(list.map((r) => r.id));
      // Runs that could not be saved stay as long as the page does.
      this.heads = [...list, ...this.heads.filter((r) => !had.has(r.id) && this.records.has(r.id))];
    } catch (e) { this.problem.textContent = "The earlier runs could not be read: " + message(e); }
    this.drawResults();
  }

  private chosenRuns(): RunHead[] { return this.heads.filter((r) => this.shown.has(r.batch) && (!this.which.value || conversation(r) === this.which.value)); }

  private chosen(): { cols: Column[]; left: string[] } { return comparable(columns(this.chosenRuns())); }

  private name(c: { title: string; edited: string }): string { return c.edited ? `${c.title} (text of ${when(c.edited)})` : c.title; }

  private label(id: string): string { return this.o.special.find((s) => s.id === id)?.label ?? shortName(id); }

  private head(c: Column, cols: Column[]): HTMLElement {
    const twice = cols.filter((x) => x.llm.id === c.llm.id).length > 1;
    const small = [c.llm.provider === "toy" && c.llm.used ? shortName(c.llm.used) : "", c.everyTurn ? "every line" : "", c.patient ? "patient" : "", c.offStory === "written" ? "mended with the story's answers" : c.offStory === "ask" ? "mended by hand" : "", twice ? when(c.batch) : "", twice && cols.some((x) => x.origin !== c.origin) ? c.origin : ""].filter(Boolean);
    return h("th", { scope: "col" }, h("span", { hint: side(c.llm.id, c.everyTurn, c.patient) }, this.label(c.llm.id)), small.length ? h("small", {}, small.join(", ")) : "");
  }

  private drawResults(): void {
    const talks = conversations(this.heads), one = talks.some((t) => t.key === this.which.value) ? this.which.value : "";
    this.which.replaceChildren(h("option", { value: "" }, "All that the ticked runs share"), ...talks.map((t) => h("option", { value: t.key }, this.name(t))));
    this.which.value = one;
    const all = batches(one ? this.heads.filter((r) => conversation(r) === one) : this.heads);
    for (const id of [...this.shown]) if (!all.some((b) => b.id === id)) this.shown.delete(id);
    if (!this.shown.size && all[0]) this.shown.add(all[0].id);
    this.batchBox.replaceChildren(...(all.length ? [h("p", { class: "su-small" }, "Tick one or more to compare.")] : [h("p", {}, "No runs yet. Choose conversations and models under Run.")]),
      ...all.map((b) => {
        const box = h("input", { type: "checkbox", checked: this.shown.has(b.id), onchange: () => { if (box.checked) this.shown.add(b.id); else this.shown.delete(b.id); this.drawTable(); } });
        const remove = h("button", { type: "button", class: "su-button", hint: LAB.remove }, "Delete");
        remove.addEventListener("click", () => { if (remove.dataset.armed) void this.forget(b.runs); else { remove.dataset.armed = "true"; remove.textContent = "Sure?"; } });
        remove.addEventListener("blur", () => { delete remove.dataset.armed; remove.textContent = "Delete"; });
        return h("div", { class: "su-lab-batch" }, h("label", { class: "su-pick", hint: LAB.batch }, box, h("span", {}, when(b.at),
          h("small", {}, `${b.scenarios === 1 ? b.runs[0]!.scenario.title : b.scenarios + " conversations"} · ${b.models.map((m) => this.label(m)).join(", ")} · ${b.origin}`))),
          h("span", { class: "su-lab-score", hint: LAB.score }, b.checks ? `${Math.round((100 * b.passed) / b.checks)}%` : "–"), remove);
      }));
    this.drawTable();
  }

  private drawTable(): void {
    const { cols, left } = this.chosen(), rows = byConversation(cols);
    this.resultPage.querySelector<HTMLElement>(".su-lab-different")!.hidden = !cols.length;
    if (cols.length && !rows.length) {
      this.table.replaceChildren(h("p", {}, "These runs have no conversation in common, so there is nothing to compare. Tick others, or choose a conversation above."));
      this.detail.replaceChildren();
      return;
    }
    if (!cols.length) { this.table.replaceChildren(); this.detail.replaceChildren(); return; }
    if (!rows.some((r) => r.key === this.opened_)) this.opened_ = rows[0]!.key;
    const score = (runs: RunHead[]) => {
      const passed = runs.reduce((n, r) => n + r.passed, 0), checks = runs.reduce((n, r) => n + r.checks, 0);
      return { value: checks ? passed / checks : null, text: !runs.length ? "–" : (checks ? `${passed} of ${checks}` : "played") + (runs.some((r) => r.stopped) ? ", cut short" : "") };
    };
    this.table.replaceChildren(left.length ? h("p", { class: "su-small" }, `Left out, because not all of these played it: ${left.join(", ")}.`) : "", h("div", { class: "su-lab-scroll" }, h("table", { class: "su-lab-table" },
      h("caption", {}, cols.length > 1 ? `Overview of ${rows.length === 1 ? "one conversation" : rows.length + " conversations"} they all played` : "Overview"),
      h("thead", {}, h("tr", {}, h("th", { scope: "col" }, h("span", { hint: LAB.measure }, "Measure")), ...cols.map((c) => this.head(c, cols)))),
      h("tbody", {}, ...overview(cols).filter((m) => m.label !== "Runs cut short" || m.values.some(Boolean)).map((m) => h("tr", {}, h("th", { scope: "row" }, h("span", { hint: m.hint }, m.label)),
        ...m.text.map((t, i) => h("td", { "data-best": m.best.includes(i) }, t, m.best.includes(i) ? h("small", { tabindex: -1, hint: LAB.best }, "best") : ""))))),
      h("tbody", {}, ...rows.map((r) => {
        const cells = r.cells.map(score), top = Math.max(...cells.map((c) => c.value ?? -1)), same = cells.every((c) => c.value === cells[0]!.value);
        return h("tr", { "data-open": r.key === this.opened_ }, h("th", { scope: "row" }, h("button", { type: "button", class: "su-link", hint: LAB.talk, "aria-pressed": String(r.key === this.opened_), onclick: () => { this.opened_ = r.key; this.drawTable(); this.detail.scrollIntoView({ block: "start" }); } }, this.name(r))),
          ...cells.map((c) => h("td", { "data-best": !same && c.value === top }, c.text)));
      })))));
    void this.drawDetail();
  }

  private async drawDetail(): Promise<void> {
    const mine = ++this.drawn, { cols } = this.chosen(), row = byConversation(cols).find((r) => r.key === this.opened_);
    if (!row) { this.detail.replaceChildren(); return; }
    // Every try is a side of its own.
    const sides = row.cells.flatMap((runs, i) => runs.map((r) => ({ col: cols[i]!, run: r, many: runs.length > 1 })));
    let records: (RunRecord | null)[];
    try { records = await Promise.all(sides.map((s) => this.record(s.run.id))); }
    catch (e) { if (mine === this.drawn) this.detail.replaceChildren(h("p", { class: "su-problem" }, "This conversation could not be read: " + message(e))); return; }
    if (mine !== this.drawn) return;
    const lines = sideBySide(records), seen = lines.filter((l) => !this.onlyDifferent || l.differs);
    this.detail.replaceChildren(h("div", { class: "su-lab-scroll" }, h("table", { class: "su-lab-table su-lab-talk" },
      h("caption", {}, this.name(row)),
      h("thead", {}, h("tr", {}, h("th", { scope: "col" }, h("span", { hint: LAB.said }, this.o.person)), ...sides.map((s) => {
        const th = this.head(s.col, cols);
        if (s.many) th.append(h("small", {}, `try ${s.run.attempt}`));
        if (s.run.stopped) th.append(h("small", {}, s.run.stopped));
        return th;
      }))),
      h("tbody", {},
        h("tr", {}, h("th", { scope: "row" }, h("i", {}, "(starts)")), ...records.map((r) => h("td", {}, h("p", {}, r?.opening ?? "")))),
        ...seen.map((l) => h("tr", {}, h("th", { scope: "row" }, l.at ? h("small", {}, clock(l.at)) : "", l.silence ? h("i", {}, "(silence)") : l.child || h("i", {}, "(a sound)"), l.note ? h("small", {}, l.note) : ""),
          ...l.turns.map((t, i) => h("td", {}, t ? h("div", {}, this.wake(t, false), this.answer(t, records[i]!)) : h("i", {}, "not played")))))))),
      seen.length ? "" : h("p", {}, "They answered alike on every line."));
  }

  private async record(id: string): Promise<RunRecord> {
    const had = this.records.get(id) ?? await this.o.host.run(id);
    this.records.set(id, had);
    return had;
  }

  // The device's reply, how the model did, and what was expected. record: adds everything recorded.
  private answer(t: RunTurn, record: RunRecord | null): HTMLElement {
    const words = t.source.startsWith("llm:") ? "the model's words" : `the ${this.o.device.toLowerCase()}'s own words`;
    const model = t.llm === "answered" ? `${words}, ${seconds(t.llmMs)}` : t.llm === "no answer" ? "no answer: " + (t.problem || "unknown") : t.llm === "not needed" ? "model not needed" : "";
    const more = record && (t.calls.length || t.understood) ? h("details", { ontoggle: (e: Event) => {
      const d = e.target as HTMLDetailsElement;
      if (d.open && d.childElementCount === 1) d.append(h("pre", {}, JSON.stringify({ understood: t.understood, source: t.source, waitedMs: t.waitedMs || undefined, calls: t.calls.map((c) => ({ ...c, system: record.prompts[String(c["system"])] ?? c["system"] })) }, null, 1)));
    } }, h("summary", { hint: LAB.recorded }, "Everything recorded")) : "";
    return h("div", { class: "su-lab-answer" }, t.off?.said ? h("p", {}, record ? "" : h("b", {}, this.o.device + ": "), h("s", {}, t.off.said)) : "",
      h("p", {}, record || t.off?.said ? "" : h("b", {}, this.o.device + ": "), t.toy || h("i", {}, "(says nothing)")), model ? h("small", {}, h("span", { tabindex: -1, hint: t.llm === "answered" ? LAB.source : t.llm === "no answer" ? LAB.noAnswer : LAB.notNeeded }, model)) : "",
      t.off ? h("small", { class: "su-lab-off" }, h("span", { tabindex: -1, hint: LAB.off }, "⚑ " + left(t.off))) : "",
      ...t.checks.map((c) => h("small", { class: "su-lab-check", "data-ok": String(c.ok) }, h("span", { tabindex: -1, hint: c.ok ? LAB.met : LAB.failed }, (c.ok ? "✓ " : "✗ ") + c.what + (c.ok ? "" : `. Got: ${c.got && c.got !== t.toy ? c.got : "other words"}`)))), more);
  }

  private async forget(runs: RunHead[]): Promise<void> {
    for (const r of runs) {
      try { await this.o.host.forget(r.id); }
      catch (e) { if (!this.unsaved.has(r.id)) { this.problem.textContent = "Not deleted: " + message(e); continue; } }
      this.records.delete(r.id);
      this.heads = this.heads.filter((x) => x.id !== r.id);
    }
    this.drawResults();
  }

  private async save(): Promise<void> {
    const ids = this.chosenRuns().map((r) => r.id);
    if (!ids.length) return;
    try {
      download(`scenario-runs-${new Date().toISOString().slice(0, 16).replace(/:/g, "")}.json`, JSON.stringify(await Promise.all(ids.map((id) => this.record(id)))));
    } catch (e) { this.table.prepend(h("p", { class: "su-problem", role: "alert" }, "Not saved: " + message(e))); }
  }

  private async open(file: File | undefined): Promise<void> {
    if (!file) return;
    try {
      const v: unknown = JSON.parse(await file.text()), found = (Array.isArray(v) ? v : [v]).filter(isRecord);
      if (!found.length) throw new Error("there are no recorded runs in it");
      this.shown.clear();
      for (const r of found) {
        await this.o.host.keep(r);
        this.records.set(r.head.id, r);
        this.heads = [r.head, ...this.heads.filter((x) => x.id !== r.head.id)];
        this.shown.add(r.head.batch);
      }
      this.drawResults();
    } catch (e) { this.drawResults(); this.table.prepend(h("p", { class: "su-problem", role: "alert" }, "The file was not added: " + message(e))); }
  }
}
