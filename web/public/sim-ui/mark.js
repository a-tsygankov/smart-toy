import { countChars, h, icon } from "./dom.js";
/** Topics that fit a line of this kind, or a mark about no line. */
export const topicsFor = (topics, line) => topics.filter((t) => t.on.includes(line ? line.role : "none"));
/** The sheet behind Mark: what is wrong, a note, and the picture taken when it was pressed. */
export class MarkForm {
    o;
    dialog;
    line = null;
    shot = "";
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
    problem = h("p", { class: "su-problem", role: "alert" });
    send = h("button", { type: "submit", class: "su-button su-primary" }, "Save mark");
    constructor(o) {
        this.o = o;
        const [noteRow, note] = this.box(this.noteLabel, 3), [betterRow, better] = this.box(h("span", {}, "A better line (optional)"), 2);
        this.note = note;
        this.better = better;
        this.betterRow = betterRow;
        this.pictureRow = h("div", { class: "su-picture" }, this.picture, h("label", { for: "su-mark-picture", class: "su-toggle" }, h("span", {}, "Send this picture of the window"), this.usePicture));
        const form = h("form", { class: "su-mark", novalidate: true, onsubmit: (e) => { e.preventDefault(); void this.submit(); } }, this.quote, this.chips, noteRow, betterRow, this.pictureRow, h("p", { class: "su-small" }, "The log, the state and the settings go with it."), this.problem, h("div", { class: "su-row" }, this.send, h("button", { type: "button", class: "su-button", onclick: () => this.dialog.close() }, "Cancel")));
        this.dialog = h("dialog", { class: "su-sheet", "aria-label": "Mark" }, h("header", {}, this.title, h("button", { type: "button", class: "su-tool", "aria-label": "Close", onclick: () => this.dialog.close() }, icon("close"))), h("div", { class: "su-sheet-body" }, form));
    }
    /** `picture` is the window as it is now, before the form covers it. */
    open(line, picture) {
        this.line = line;
        this.shot = "";
        this.title.textContent = line ? "Mark this line" : "Mark this moment";
        this.quote.hidden = !line;
        this.quote.textContent = line ? `${line.who}: ${line.text}` : "";
        this.note.value = this.better.value = this.problem.textContent = "";
        const topics = topicsFor(this.o.topics, line);
        this.chips.replaceChildren(...topics.map((t, i) => h("label", { class: "su-chip", "data-hint": t.hint }, h("input", { type: "radio", name: "su-topic", value: t.id, checked: i === 0, onchange: () => this.topicChanged() }), h("span", {}, t.label))));
        this.pictureRow.hidden = true;
        this.usePicture.checked = true;
        const taken = picture.then((url) => {
            if (this.taking !== taken)
                return;
            this.shot = url;
            this.pictureRow.hidden = !url;
            if (url)
                this.picture.src = url;
        });
        this.taking = taken;
        this.topicChanged();
        this.fit(this.note);
        this.fit(this.better);
        if (!this.dialog.open)
            this.dialog.showModal();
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
    box(label, rows) {
        const area = h("textarea", { rows }), count = h("span", { class: "su-count" });
        area.addEventListener("input", () => this.fit(area));
        return [h("label", { class: "su-text" }, label, area, count), area];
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
        this.send.disabled = true;
        const line = this.line;
        try {
            await this.taking;
            const said = await this.o.save({ line, topic: topic.id, note, better, windowShot: this.usePicture.checked ? this.shot : "" });
            this.dialog.close();
            this.o.saved(line, topic, said);
        }
        catch (e) {
            this.problem.textContent = `Not saved: ${e instanceof Error ? e.message : e}. Your text is still here; try again.`;
        }
        finally {
            this.send.disabled = false;
        }
    }
}
