import { h, keep } from "./dom.js";
import { hintLang, PRESSED } from "./hint.js";
/**
 * Popup hints for everything that has one (setHint, or `data-hint` and
 * `data-hint-ru` in the page): on hover after a moment, on keyboard focus, and
 * by touch. A long touch shows a control's hint and does not press it; what
 * cannot be pressed, such as a table header, shows its hint on a tap.
 * Whether and in which language is kept under `<storageKey>.hints` and `.hintLang`.
 */
export class Hints {
    storageKey;
    box = h("div", { class: "su-hint", role: "tooltip", id: "su-hint", popover: "manual" });
    timer;
    owner = null;
    described = null;
    swallow = false;
    keyboard = false; // the last move was by keyboard
    tapped = null;
    over = null; // under the mouse
    constructor(root, storageKey) {
        this.storageKey = storageKey;
        root.append(this.box);
        this.settingsChanged();
        const near = (e) => (e instanceof Element ? e.closest("[data-hint]") : null);
        document.addEventListener("pointerover", (e) => { if (e.pointerType === "mouse")
            this.later(this.over = near(e.target), 450); });
        document.addEventListener("pointerout", (e) => { if (e.pointerType === "mouse" && near(e.target) !== near(e.relatedTarget))
            this.hide(); });
        document.addEventListener("focusin", (e) => { if (this.keyboard)
            this.later(near(e.target), 250); });
        document.addEventListener("focusout", () => { if (this.keyboard)
            this.hide(); });
        document.addEventListener("pointerdown", (e) => {
            this.hide();
            this.keyboard = this.swallow = false;
            this.tapped = null;
            const t = near(e.target);
            if (e.pointerType === "mouse" || !t || t.hasAttribute("data-hold"))
                return;
            if (e.target instanceof Element && e.target.closest(PRESSED))
                this.later(t, 550, true);
            else
                this.tapped = t;
        });
        document.addEventListener("pointerup", (e) => {
            if (e.pointerType === "mouse")
                return;
            clearTimeout(this.timer);
            // Shown until the next touch: there is no pointer to take away.
            if (this.tapped)
                this.later(this.tapped, 0);
            this.tapped = null;
        });
        // The finger scrolls instead.
        document.addEventListener("pointercancel", () => { clearTimeout(this.timer); this.tapped = null; });
        document.addEventListener("click", (e) => {
            if (this.swallow) {
                e.preventDefault();
                e.stopPropagation();
            }
            this.swallow = false;
        }, true);
        document.addEventListener("contextmenu", (e) => { if (this.swallow)
            e.preventDefault(); });
        document.addEventListener("keydown", (e) => {
            if (e.key === "Tab")
                this.keyboard = true;
            else if (!["Shift", "Control", "Alt", "Meta"].includes(e.key))
                this.hide(); // Escape too, and typing
        });
        document.addEventListener("scroll", () => {
            this.hide();
            if (this.over?.matches(":hover"))
                this.later(this.over, 450); // once the page rests
        }, true);
    }
    get enabled() { return keep.get(this.storageKey + ".hints") !== "0"; }
    get lang() { return hintLang(keep.get(this.storageKey + ".hintLang"), navigator.language); }
    /** The page underlines what has a hint only while hints are on. */
    settingsChanged() {
        this.hide();
        document.documentElement.toggleAttribute("data-hints", this.enabled);
    }
    hide() {
        clearTimeout(this.timer);
        if (!this.owner)
            return;
        this.described?.removeAttribute("aria-describedby");
        this.owner = this.described = null;
        this.box.hidePopover?.();
    }
    later(el, ms, touch = false) {
        if (el === this.owner && el)
            return;
        this.hide();
        if (el && this.enabled)
            this.timer = setTimeout(() => { this.swallow = touch; this.show(el); }, ms);
    }
    show(el) {
        const lang = this.lang, ru = el.getAttribute("data-hint-ru"), text = (lang === "ru" && ru) || el.getAttribute("data-hint");
        if (!text || !el.isConnected)
            return;
        this.owner = el;
        this.box.textContent = text;
        this.box.lang = lang === "ru" && ru ? "ru" : "en";
        // In a labelled field the control itself is what a screen reader reads.
        const active = document.activeElement;
        this.described = active && active !== el && el.contains(active) ? active : el;
        this.described.setAttribute("aria-describedby", "su-hint");
        // The top layer, so a hint also shows over an open sheet.
        (el.closest("dialog") ?? document.body).append(this.box);
        this.box.showPopover?.();
        const r = el.getBoundingClientRect(), b = this.box.getBoundingClientRect();
        const above = r.top > b.height + 14;
        this.box.style.left = Math.max(8, Math.min(innerWidth - b.width - 8, r.left + r.width / 2 - b.width / 2)) + "px";
        this.box.style.top = Math.max(8, above ? r.top - b.height - 8 : Math.min(innerHeight - b.height - 8, r.bottom + 8)) + "px";
    }
}
