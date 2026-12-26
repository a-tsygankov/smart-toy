import { captureWindow } from "./capture.js";
import { h, icon, keep } from "./dom.js";
import { hintWords, setHint } from "./hint.js";
import { marked, UI } from "./hint-words.js";
import { Hints } from "./hints.js";
import { MarkForm } from "./mark.js";
import { SettingsView } from "./settings.js";
import { TalkController } from "./talk.js";
const TALK_LABEL = {
    idle: ["Hold to talk", "or tap to start"],
    holding: ["Listening", "let go when done"],
    latched: ["Listening", "tap to stop"],
    finishing: ["Listening", "catching the last words"],
    closing: ["Sending", ""],
};
const MAX_LINES = 300;
/**
 * The whole interface of a simulator. The page never scrolls: the picture, the
 * indicators and the main buttons stay put, only the chat log moves.
 */
export class SimUi {
    o;
    /** Put the device's picture here. */
    stage = h("div", { class: "su-stage" });
    talk;
    root;
    caption = h("p", { class: "su-caption", "aria-live": "polite" });
    health = h("div", { class: "su-health", role: "group", "aria-label": "Status" });
    healthNodes = new Map();
    healthItems = [];
    healthBox = h("div", { class: "su-details", popover: "auto", role: "dialog", "aria-label": "Status details" });
    healthOpen = "";
    log = h("ol", { class: "su-log", tabindex: 0, "aria-label": "Conversation" });
    latest;
    empty = h("p", { class: "su-empty" }, "Nothing said yet. Hold the button and talk, or type above.");
    lines = new Map();
    text = h("input", { class: "su-words", enterkeyhint: "send", autocomplete: "off", maxlength: 200 });
    talkButton;
    talkText = h("strong", {});
    talkMore = h("small", {});
    muteButton;
    muted = false;
    growButton;
    folded = false;
    logAt = -1; // where the conversation was before the picture grew; -1 is its end
    toasts = h("div", { class: "su-toasts", role: "status" });
    banner = h("div", { class: "su-banner", role: "status", hidden: true });
    settings;
    sheets = new Map();
    mark;
    draftText = h("span", {});
    draftBar = h("button", { type: "button", class: "su-draft", hidden: true, hint: UI.draft, onclick: () => this.mark.resume() }, icon("flag"), this.draftText, h("strong", {}, "Continue"));
    groups = [];
    hints;
    constructor(mount, o) {
        this.o = o;
        this.settings = new SettingsView((id, value) => this.set(id, value), o.storageKey);
        this.mark = new MarkForm({
            topics: o.topics, noteMax: o.noteMax, save: o.onMark,
            store: { get: () => keep.get(o.storageKey + ".mark"), set: (v) => keep.set(o.storageKey + ".mark", v) },
            find: (id) => this.lines.get(id)?.line,
            waiting: (draft) => this.showDraft(draft),
            saved: (line, topic, message) => {
                if (line)
                    this.patchLine(line.id, { marked: topic.label });
                this.toast(message);
            },
        });
        this.talkButton = h("button", { type: "button", class: "su-talk", "data-hold": true, hint: UI.talk }, icon("mic"), h("span", {}, this.talkText, this.talkMore));
        this.talk = new TalkController(o.talk, o.timing, (phase) => this.talkChanged(phase));
        this.wireTalk();
        this.talkChanged("idle");
        setInterval(() => this.talk.tick(), 50);
        this.muteButton = this.control("mic", "Mute", UI.mute, () => { this.setMuted(!this.muted); o.onMute(this.muted); });
        const stop = this.control("stop", "Stop", UI.stop, () => { this.talk.abort(); o.onStop(); });
        const mark = this.control("flag", "Mark", UI.mark, () => this.openMark(null));
        mark.id = "su-mark-now";
        const words = h("form", { class: "su-type", autocomplete: "off", onsubmit: (e) => { e.preventDefault(); this.submitText(); } }, this.text, h("button", { type: "submit", class: "su-tool su-send", "aria-label": "Say it", hint: UI.send }, icon("send")));
        this.text.placeholder = o.textPlaceholder;
        this.text.setAttribute("aria-label", o.textPlaceholder);
        setHint(this.text, UI.words);
        this.latest = h("button", { type: "button", class: "su-latest", hidden: true, hint: UI.latest, onclick: () => this.toEnd() }, "Newest ", icon("down"));
        this.log.addEventListener("scroll", () => { this.latest.hidden = this.atEnd(); });
        const fold = h("button", { type: "button", class: "su-tool su-fold", "aria-label": "Fold the picture", hint: UI.fold, onclick: () => this.fold(!this.folded) }, icon("up"));
        this.growButton = h("button", { type: "button", class: "su-tool su-grow", onclick: () => this.grow(!this.large) });
        const extra = (o.sheets ?? []).map((s) => this.sheetButton(s.id, s.title, s.hint, s.icon, s.content, s.wide));
        this.root = h("div", { class: "su" }, h("header", { class: "su-top" }, h("h1", {}, o.title), this.health, h("nav", { "aria-label": "Pages" }, ...extra, this.sheetButton("settings", "Settings", UI.settings, "gear", this.settings.node), this.sheetButton("help", "Help", UI.help, "help", this.helpView()))), this.banner, h("main", { class: "su-main" }, h("section", { class: "su-toy", "aria-label": "Toy" }, h("div", { class: "su-frame" }, this.stage, this.growButton, fold), this.caption), h("section", { class: "su-chat", "aria-label": "Conversation" }, words, this.draftBar, h("div", { class: "su-log-box" }, this.empty, this.log, this.latest)), h("section", { class: "su-dock", "aria-label": "Controls" }, this.talkButton, h("div", { class: "su-controls" }, stop, this.muteButton, mark))), this.toasts, this.healthBox, this.mark.dialog, ...this.sheets.values());
        mount.append(this.root);
        this.hints = new Hints(document.body, o.storageKey);
        this.healthBox.addEventListener("toggle", (e) => { if (e.newState === "closed")
            this.healthOpen = ""; });
        this.fold(keep.get(o.storageKey + ".folded") === "1");
        this.grow(false);
        addEventListener("keydown", (e) => {
            if (e.key === "Escape" && this.large && !document.querySelector("dialog[open]"))
                this.grow(false);
        });
        this.theme(keep.get(o.storageKey + ".theme") ?? "auto");
        this.setSettings([]);
        this.showDraft(this.mark.pending);
        this.fitScreen();
    }
    // ---------------------------------------------------------------- output
    setCaption(text) { if (this.caption.textContent !== text)
        this.caption.textContent = text; }
    setMuted(muted) {
        if (muted === this.muted && this.muteButton.hasAttribute("aria-pressed"))
            return;
        this.muted = muted;
        this.muteButton.setAttribute("aria-pressed", String(muted));
        this.muteButton.replaceChildren(icon(muted ? "micOff" : "mic"), h("span", {}, muted ? "Muted" : "Mute"));
    }
    /** What the device is doing, for the colour around its picture: any word, styled by [data-mode]. */
    setMode(mode) { if (this.root.dataset.mode !== mode)
        this.root.dataset.mode = mode; }
    setHealth(items) {
        this.healthItems = items;
        if (items.length !== this.healthNodes.size || items.some((i) => !this.healthNodes.has(i.id))) {
            this.healthNodes.clear();
            this.health.replaceChildren(...items.map((i) => {
                const label = h("span", { class: "su-h-label" }), value = h("span", { class: "su-h-value" }), bar = h("span", { class: "su-h-bar" });
                const button = h("button", { type: "button", class: "su-h", "data-id": i.id, onclick: () => this.showHealth(i.id, button) }, h("span", { class: "su-dot" }), h("span", { class: "su-h-text" }, label, value), bar);
                this.healthNodes.set(i.id, { button, label, value, bar });
                return button;
            }));
        }
        for (const i of items) {
            const n = this.healthNodes.get(i.id);
            if (n.label.textContent !== i.label)
                n.label.textContent = i.label;
            if (n.value.textContent !== i.value)
                n.value.textContent = i.value;
            n.button.dataset.level = i.level;
            setHint(n.button, i.hint);
            n.bar.hidden = i.meter === undefined;
            if (i.meter !== undefined)
                n.bar.style.setProperty("--level", String(Math.max(0, Math.min(1, i.meter))));
        }
        if (this.healthOpen)
            this.fillHealth();
    }
    addLine(line) {
        const follow = this.atEnd(), node = h("li", { class: "su-line", "data-role": line.role });
        this.lines.set(line.id, { line, node });
        this.drawLine(line.id);
        this.log.append(node);
        this.empty.hidden = true;
        if (this.lines.size > MAX_LINES) {
            const [oldest, old] = this.lines.entries().next().value;
            old.node.remove();
            this.lines.delete(oldest);
        }
        if (follow)
            this.toEnd();
        else
            this.latest.hidden = false;
    }
    patchLine(id, change) {
        const had = this.lines.get(id);
        if (!had)
            return;
        Object.assign(had.line, change);
        this.drawLine(id);
    }
    clearLines() {
        this.lines.clear();
        this.log.replaceChildren();
        this.empty.hidden = false;
    }
    setSettings(groups) {
        this.groups = groups;
        const own = { id: "window", title: "This window", hint: UI.windowGroup, items: [
                { id: "su.theme", label: "Colours", kind: "select", value: keep.get(this.o.storageKey + ".theme") ?? "auto", hint: UI.theme,
                    options: [{ value: "auto", label: "As this device" }, { value: "light", label: "Light" }, { value: "dark", label: "Dark" }] },
                { id: "su.hints", label: "Popup hints", kind: "toggle", value: keep.get(this.o.storageKey + ".hints") !== "0", hint: UI.hints },
                { id: "su.hintLang", label: "Hint language", kind: "select", value: keep.get(this.o.storageKey + ".hintLang") ?? "auto", hint: UI.hintLang,
                    options: [{ value: "auto", label: "As this device" }, { value: "en", label: "English" }, { value: "ru", label: "Русский" }] },
                { id: "su.version", label: "Version", kind: "info", value: this.o.version, hint: UI.version },
            ] };
        this.settings.show([...groups, own]);
    }
    toast(message, level = "ok") {
        const t = h("p", { "data-level": level }, message);
        this.toasts.append(t);
        while (this.toasts.childElementCount > 3)
            this.toasts.firstElementChild.remove();
        setTimeout(() => t.remove(), level === "bad" ? 9000 : 4500);
    }
    /** A message that stays until its button is used. Null hides it. */
    setBanner(message, action = "", run = () => { }) {
        this.banner.hidden = message === null;
        this.banner.replaceChildren(...(message === null ? [] : [h("span", {}, message), h("button", { type: "button", class: "su-button", onclick: run }, action)]));
    }
    openSheet(id) {
        const s = this.sheets.get(id);
        if (!s || s.open)
            return;
        s.showModal();
        this.o.sheets?.find((x) => x.id === id)?.onOpen?.();
    }
    openMark(line) { this.mark.open(line, captureWindow); }
    /** True while something typed would be lost by a reload. */
    get busy() { return this.mark.dialog.open || this.talk.phase !== "idle" || this.text.value.trim() !== ""; }
    // ---------------------------------------------------------------- parts
    set(id, value) {
        if (id === "su.theme")
            this.theme(String(value));
        else if (id === "su.hints")
            keep.set(this.o.storageKey + ".hints", value ? "1" : "0");
        else if (id === "su.hintLang")
            keep.set(this.o.storageKey + ".hintLang", String(value));
        else {
            this.o.onSetting(id, value);
            return;
        }
        this.hints?.settingsChanged();
        this.setSettings(this.groups);
    }
    theme(name) {
        keep.set(this.o.storageKey + ".theme", name);
        if (name === "light" || name === "dark")
            document.documentElement.dataset.theme = name;
        else
            delete document.documentElement.dataset.theme;
    }
    // A mark that waits stays in view above the conversation.
    showDraft(draft) {
        this.draftBar.hidden = !draft;
        if (draft)
            this.draftText.textContent = "Mark not sent yet" + (draft.note || draft.better ? ": " + (draft.note || draft.better) : "");
    }
    get large() { return this.root.hasAttribute("data-large"); }
    // The character as large as the screen allows: the indicators and the
    // conversation step aside, the caption and the buttons stay. Not remembered,
    // so that every visit starts with the conversation in view.
    grow(on) {
        const was = this.large;
        if (on && !was)
            this.logAt = this.atEnd() ? -1 : this.log.scrollTop;
        this.root.toggleAttribute("data-large", on);
        this.root.toggleAttribute("data-folded", this.folded && !on);
        this.growButton.replaceChildren(icon(on ? "shrink" : "grow"));
        this.growButton.setAttribute("aria-label", on ? "Show the conversation" : "Enlarge the picture");
        setHint(this.growButton, on ? UI.shrink : UI.grow);
        // A hidden list forgets where it was.
        if (was && !on) {
            if (this.logAt < 0)
                this.toEnd();
            else
                this.log.scrollTop = this.logAt;
        }
    }
    fold(on) {
        this.folded = on;
        this.root.toggleAttribute("data-folded", on);
        keep.set(this.o.storageKey + ".folded", on ? "1" : "0");
        const b = this.root.querySelector(".su-fold");
        b.setAttribute("aria-label", on ? "Unfold the picture" : "Fold the picture");
        b.setAttribute("aria-expanded", String(!on));
    }
    control(name, label, hint, run) {
        return h("button", { type: "button", class: "su-control", hint, onclick: run }, icon(name), h("span", {}, label));
    }
    sheetButton(id, title, hint, iconName, content, wide = false) {
        const close = h("button", { type: "button", class: "su-tool", "aria-label": "Close", hint: id === "settings" ? UI.close : UI.closeSheet }, icon("close"));
        const d = h("dialog", { class: "su-sheet", "aria-label": title, "data-sheet": id, "data-wide": wide }, h("header", {}, h("h2", {}, title), close), h("div", { class: "su-sheet-body" }, content));
        close.addEventListener("click", () => d.close());
        d.addEventListener("click", (e) => { if (e.target === d)
            d.close(); }); // beside the sheet
        this.sheets.set(id, d);
        return h("button", { type: "button", class: "su-tool", "aria-label": title, hint, "data-open": id, onclick: () => this.openSheet(id) }, icon(iconName));
    }
    helpView() {
        return h("div", { class: "su-help" }, ...this.o.help.map((s, i) => h("details", { class: "su-group", open: s.open ?? i === 0 }, h("summary", {}, s.title), h("dl", {}, ...s.items.map(([k, v]) => h("div", {}, h("dt", {}, k), h("dd", {}, v)))))));
    }
    showHealth(id, from) {
        this.healthOpen = id;
        this.fillHealth();
        this.healthBox.showPopover();
        const r = from.getBoundingClientRect(), b = this.healthBox.getBoundingClientRect();
        this.healthBox.style.left = Math.max(8, Math.min(innerWidth - b.width - 8, r.left)) + "px";
        this.healthBox.style.top = r.bottom + 6 + "px";
    }
    fillHealth() {
        const i = this.healthItems.find((x) => x.id === this.healthOpen);
        if (!i)
            return;
        const now = JSON.stringify([i.id, i.value, i.hint, i.details, i.action, i.actions, this.hints?.lang]);
        if (this.healthBox.dataset.shown === now)
            return;
        this.healthBox.dataset.shown = now;
        this.healthBox.replaceChildren(h("h2", {}, `${i.label}: ${i.value}`), i.hint ? h("p", { class: "su-small" }, hintWords(i.hint, this.hints?.lang ?? "en")) : "", i.details?.length ? h("ul", {}, ...i.details.map((d) => h("li", {}, d))) : "", i.action ? h("button", { type: "button", class: "su-button", hint: i.actionHint, onclick: () => this.o.onHealthAction?.(i.id) }, i.action) : "", ...(i.actions ?? []).flatMap((a) => [" ", h("button", { type: "button", class: "su-button", hint: a.hint, onclick: () => this.o.onHealthAction?.(i.id, a.id) }, a.label)]));
    }
    drawLine(id) {
        const { line, node } = this.lines.get(id);
        const flag = line.markable === false ? "" : h("button", { type: "button", class: "su-tool su-flag", "aria-label": `Mark: ${line.text.slice(0, 60)}`, "aria-pressed": line.marked ? "true" : undefined,
            hint: line.marked ? marked(line.marked) : UI.flag, onclick: () => this.openMark(line) }, icon("flag"));
        const small = [line.marked ? `marked: ${line.marked}` : "", line.meta ?? ""].filter(Boolean).join(" · ");
        node.toggleAttribute("data-marked", !!line.marked);
        node.replaceChildren(h("span", { class: "su-who", tabindex: -1, hint: this.o.roleHints?.[line.role] }, line.who), h("p", {}, line.text, small ? h("small", {}, small) : ""), flag);
    }
    atEnd() { return this.log.scrollHeight - this.log.scrollTop - this.log.clientHeight < 40; }
    toEnd() { this.log.scrollTop = this.log.scrollHeight; this.latest.hidden = true; }
    submitText() {
        const words = this.text.value.trim();
        if (!words)
            return;
        this.text.value = "";
        this.toEnd();
        this.o.onText(words);
    }
    talkChanged(phase) {
        const [title, more] = TALK_LABEL[phase];
        this.talkText.textContent = title;
        this.talkMore.textContent = more;
        this.talkButton.dataset.phase = phase;
        this.talkButton.setAttribute("aria-pressed", String(phase !== "idle" && phase !== "closing"));
    }
    wireTalk() {
        const b = this.talkButton;
        let pointer = -1;
        b.addEventListener("pointerdown", (e) => {
            if (e.button || pointer >= 0)
                return;
            e.preventDefault();
            pointer = e.pointerId;
            // The finger may slide off the button without ending the turn.
            try {
                b.setPointerCapture(e.pointerId);
            }
            catch { /* already gone */ }
            this.talk.press();
        });
        b.addEventListener("pointerup", (e) => { if (e.pointerId === pointer) {
            pointer = -1;
            this.talk.release();
        } });
        for (const type of ["pointercancel", "lostpointercapture"])
            b.addEventListener(type, (e) => { if (e.pointerId === pointer) {
                pointer = -1;
                this.talk.lost();
            } });
        // A long touch must not select text, open a menu or start a drag.
        for (const type of ["contextmenu", "selectstart", "dragstart"])
            b.addEventListener(type, (e) => e.preventDefault());
        b.addEventListener("touchstart", (e) => e.preventDefault(), { passive: false });
        let key = "";
        const talks = (e) => e.code === "Space" ? e.target === document.body || e.target === b || e.target === this.log : e.code === "Enter" && e.target === b;
        addEventListener("keydown", (e) => {
            if (!talks(e) || document.querySelector("dialog[open]"))
                return;
            e.preventDefault();
            if (!e.repeat && !key) {
                key = e.code;
                this.talk.press();
            }
        });
        addEventListener("keyup", (e) => { if (e.code === key) {
            key = "";
            e.preventDefault();
            this.talk.release();
        } });
        addEventListener("blur", () => { if (key) {
            key = "";
            this.talk.lost();
        } });
        // A screen reader's press has no pointer or key behind it.
        b.addEventListener("click", (e) => { if (e.detail === 0 && pointer < 0 && !key && !e.pointerType) {
            this.talk.press();
            this.talk.release();
        } });
    }
    // Phones: the keyboard covers part of the page instead of shrinking it.
    fitScreen() {
        const v = window.visualViewport;
        if (!v)
            return;
        const fit = () => {
            if (v.scale > 1.01)
                return; // zoomed in: leave the layout alone
            document.documentElement.style.setProperty("--su-height", v.height + "px");
            this.root.toggleAttribute("data-typing", innerHeight - v.height > 120);
            if (v.offsetTop)
                scrollTo(0, 0);
        };
        v.addEventListener("resize", fit);
        v.addEventListener("scroll", fit);
        fit();
    }
}
