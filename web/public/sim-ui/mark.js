import { countChars, h, icon } from "./dom.js";
import { lineNow, readDraft, sameLine, worthKeeping, writeDraft } from "./draft.js";
import { MARK } from "./hint-words.js";
/** Topics that fit a line of this kind, or a mark about no line. */
export const topicsFor = (topics, line) => topics.filter((t) => t.on.includes(line ? line.role : "none"));
/** The sheet behind Mark: what is wrong, a note, and the picture taken when it was pressed. */
export class MarkForm {
    o;
    dialog;
    draft;
    sending = false;
    taking = Promise.resolve();
    title = h("h2", {});
    quote = h("blockquote", { class: "su-quote" });
    chips = h("div", { class: "su-chips", role: "radiogroup", "aria-label": "What is it about?" });
    note;
    better;
    betterRow;
    noteLabel = h("span", {});
    picture = h("img", { alt: "The window when you pressed Mark" });
    usePicture = h("input", { type: "checkbox", role: "switch", id: "su-mark-picture" });
    pictureRow;
    form;
    other = h("div", { class: "su-other", role: "status", hidden: true });
    discard = h("button", { type: "button", class: "su-button", hint: MARK.discard }, "Discard");
    problem = h("p", { class: "su-problem", role: "alert" });
    send = h("button", { type: "submit", class: "su-button su-primary", hint: MARK.save }, "Save mark");
    constructor(o) {
        this.o = o;
        const [noteRow, note] = this.box(this.noteLabel, 3, MARK.note), [betterRow, better] = this.box(h("span", {}, "A better line (optional)"), 2, MARK.better);
        this.note = note;
        this.better = better;
        this.betterRow = betterRow;
        this.pictureRow = h("div", { class: "su-picture" }, this.picture, h("label", { for: "su-mark-picture", class: "su-toggle", hint: MARK.picture }, h("span", {}, "Send this picture of the window"), this.usePicture));
        const form = this.form = h("form", { class: "su-mark", novalidate: true, onsubmit: (e) => { e.preventDefault(); void this.submit(); } }, this.other, this.quote, this.chips, noteRow, betterRow, this.pictureRow, h("p", { class: "su-small" }, "The log, the state and the settings go with it."), this.problem, h("div", { class: "su-row" }, this.send, this.discard));
        this.dialog = h("dialog", { class: "su-sheet", "aria-label": "Mark" }, h("header", {}, this.title, h("button", { type: "button", class: "su-tool su-minimise", "aria-label": "Minimise", hint: MARK.minimise, onclick: () => this.dialog.close() }, icon("down"), h("span", {}, "Minimise"))), h("div", { class: "su-sheet-body" }, form));
        this.discard.addEventListener("click", () => { if (worthKeeping(this.draft) && this.discard.dataset.armed !== "true")
            this.armed(true);
        else
            this.forget(); });
        this.discard.addEventListener("blur", () => this.armed(false));
        this.usePicture.addEventListener("change", () => { if (this.draft) {
            this.draft.useShot = this.usePicture.checked;
            this.keep();
        } });
        // However it closes (Minimise, Escape, the phone's back gesture), the draft stays.
        this.dialog.addEventListener("close", () => {
            if (!worthKeeping(this.draft))
                this.draft = null;
            o.waiting(this.draft);
        });
        this.draft = readDraft(o.store.get());
        this.fill();
    }
    /**
     * Opens the form for a line, or for none. A mark that was not sent yet comes
     * back as it was, and the line pressed now is offered to it.
     * `picture` is the window as it is now, before the form covers it.
     */
    open(line, picture) {
        if (worthKeeping(this.draft)) {
            this.offer(this.sending || sameLine(line, this.draft.line) ? undefined : line);
            return this.show();
        }
        const draft = { line, topic: topicsFor(this.o.topics, line)[0]?.id ?? "", picked: false, note: "", better: "", shot: "", useShot: true, at: new Date().toISOString() };
        this.draft = draft;
        this.taking = picture().then((url) => {
            if (this.draft !== draft)
                return;
            draft.shot = url;
            this.showPicture();
            this.keep();
        });
        this.fill();
        this.offer(undefined);
        this.show();
    }
    /** The mark that was not sent yet, also one from before a reload. */
    get pending() { return worthKeeping(this.draft) ? this.draft : null; }
    /** Back to the mark that was not sent yet. */
    resume() { this.offer(undefined); this.show(); }
    show() {
        if (!this.dialog.open)
            this.dialog.showModal();
        this.fit(this.note);
        this.fit(this.better);
    }
    // The form as the draft says.
    fill() {
        const d = this.draft;
        if (!d)
            return;
        const topics = topicsFor(this.o.topics, d.line);
        if (!topics.some((t) => t.id === d.topic))
            d.topic = topics[0]?.id ?? "";
        this.title.textContent = d.line ? "Mark this line" : "Mark this moment";
        this.quote.hidden = !d.line;
        this.quote.textContent = d.line ? `${d.line.who}: ${d.line.text}` : "";
        this.note.value = d.note;
        this.better.value = d.better;
        this.problem.textContent = "";
        this.chips.replaceChildren(...topics.map((t) => h("label", { class: "su-chip", hint: t.hint }, h("input", { type: "radio", name: "su-topic", value: t.id, checked: t.id === d.topic, onchange: () => { d.topic = t.id; d.picked = true; this.topicChanged(); this.keep(); } }), h("span", {}, t.label))));
        this.usePicture.checked = d.useShot;
        this.showPicture();
        this.topicChanged();
        this.armed(false);
    }
    showPicture() {
        const url = this.draft?.shot ?? "";
        this.pictureRow.hidden = !url;
        if (url)
            this.picture.src = url;
    }
    // Another line was pressed while a mark waits: undefined hides the question.
    offer(line) {
        this.other.hidden = line === undefined;
        if (line === undefined)
            return;
        this.other.replaceChildren(h("p", {}, "This is the mark you have not sent yet. ", line ? `You pressed another line: “${line.text}”` : "You pressed Mark without a line."), h("button", { type: "button", class: "su-button", hint: MARK.move, onclick: () => { if (this.draft) {
                this.draft.line = line;
                this.fill();
                this.offer(undefined);
                this.keep();
            } } }, line ? "Move it to that line" : "Make it about no line"));
    }
    // Kept with every letter, so that nothing that happens to the page loses it.
    keep() { writeDraft(this.draft, this.o.store.set); }
    forget() {
        this.draft = null;
        this.keep();
        this.dialog.close();
        this.o.waiting(null);
    }
    // Discarding text takes a second press.
    armed(on) {
        this.discard.dataset.armed = String(on);
        this.discard.textContent = on ? "Press again to discard" : "Discard";
    }
    get topic() {
        const id = this.chips.querySelector("input:checked")?.value;
        return this.o.topics.find((t) => t.id === id);
    }
    topicChanged() {
        const t = this.topic;
        this.betterRow.hidden = !t?.better;
        this.noteLabel.textContent = t?.noteOptional ? "Note (optional)" : "What happened, and what did you expect?";
    }
    box(label, rows, hint) {
        const area = h("textarea", { rows }), count = h("span", { class: "su-count" });
        area.addEventListener("input", () => {
            this.fit(area);
            if (this.draft) {
                this.draft.note = this.note.value;
                this.draft.better = this.better.value;
                this.keep();
            }
        });
        return [h("label", { class: "su-text", hint }, label, area, count), area];
    }
    // Shows how much is typed and grows the box. Too long a text is shown, not cut.
    fit(area) {
        const n = countChars(area.value), max = this.o.noteMax, out = area.nextElementSibling;
        out.textContent = n > max ? `${n} / ${max}, please shorten it` : `${n} / ${max}`;
        out.dataset.level = n > max ? "bad" : n >= max * 0.9 ? "warn" : "";
        area.style.height = "auto";
        if (area.scrollHeight)
            area.style.height = area.scrollHeight + 2 + "px";
        return n <= max;
    }
    async submit() {
        const draft = this.draft;
        if (!draft || this.sending)
            return;
        const topic = this.topic, fits = this.fit(this.note), betterFits = !topic?.better || this.fit(this.better);
        if (!topic || !fits || !betterFits) {
            this.problem.textContent = topic ? "A text is too long." : "Pick what it is about.";
            return;
        }
        const note = this.note.value.trim(), better = topic.better ? this.better.value.trim() : "";
        if (!note && !topic.noteOptional) {
            this.problem.textContent = "Write a few words about what happened.";
            this.note.focus();
            return;
        }
        this.problem.textContent = "";
        this.send.disabled = this.sending = true;
        this.form.inert = true; // what is sent is what is seen
        const line = lineNow(draft.line, this.o.find);
        try {
            await this.taking;
            const said = await this.o.save({ line, topic: topic.id, note, better, windowShot: draft.useShot ? draft.shot : "", at: draft.at });
            this.forget();
            this.o.saved(line, topic, said);
        }
        catch (e) {
            this.problem.textContent = `Not saved: ${e instanceof Error ? e.message : e}. Your text is still here; try again.`;
        }
        finally {
            this.send.disabled = this.sending = this.form.inert = false;
        }
    }
}
