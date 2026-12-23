import { h } from "./dom.js";
/**
 * Popup hints for everything with `data-hint`: on hover after a moment, on
 * keyboard focus, and on a long touch (which then does not press the control).
 */
export class Hints {
    enabled;
    box = h("div", { class: "su-hint", role: "tooltip", id: "su-hint", popover: "manual" });
    timer;
    owner = null;
    swallow = false;
    constructor(root, enabled) {
        this.enabled = enabled;
        root.append(this.box);
        const target = (e) => (e.target instanceof Element ? e.target.closest("[data-hint]") : null);
        document.addEventListener("pointerover", (e) => { if (e.pointerType === "mouse")
            this.later(target(e), 450); });
        document.addEventListener("pointerout", (e) => { if (e.pointerType === "mouse" && target(e) !== (e.relatedTarget instanceof Element ? e.relatedTarget.closest("[data-hint]") : null))
            this.hide(); });
        document.addEventListener("focusin", (e) => { const t = target(e); if (t?.matches(":focus-visible:not(input, textarea, select)"))
            this.later(t, 250); });
        document.addEventListener("focusout", () => this.hide());
        document.addEventListener("pointerdown", (e) => {
            this.hide();
            this.swallow = false;
            const t = target(e);
            if (e.pointerType !== "mouse" && t && !t.hasAttribute("data-hold"))
                this.later(t, 550, true);
        });
        for (const type of ["pointerup", "pointercancel"])
            document.addEventListener(type, (e) => {
                if (e.pointerType === "mouse")
                    return;
                clearTimeout(this.timer);
                if (this.owner)
                    setTimeout(() => this.hide(), 1800);
            });
        document.addEventListener("click", (e) => {
            if (this.swallow) {
                e.preventDefault();
                e.stopPropagation();
            }
            this.swallow = false;
        }, true);
        document.addEventListener("keydown", (e) => { if (e.key === "Escape")
            this.hide(); });
        document.addEventListener("scroll", () => this.hide(), true);
    }
    hide() {
        clearTimeout(this.timer);
        if (!this.owner)
            return;
        this.owner.removeAttribute("aria-describedby");
        this.owner = null;
        this.box.hidePopover?.();
    }
    later(el, ms, touch = false) {
        if (el === this.owner && el)
            return;
        this.hide();
        if (el && this.enabled())
            this.timer = setTimeout(() => { this.swallow = touch; this.show(el); }, ms);
    }
    show(el) {
        const text = el.getAttribute("data-hint");
        if (!text || !el.isConnected)
            return;
        this.owner = el;
        this.box.textContent = text;
        el.setAttribute("aria-describedby", "su-hint");
        // The top layer, so a hint also shows over an open sheet.
        (el.closest("dialog") ?? document.body).append(this.box);
        this.box.showPopover?.();
        const r = el.getBoundingClientRect(), b = this.box.getBoundingClientRect();
        const above = r.top > b.height + 14;
        this.box.style.left = Math.max(8, Math.min(innerWidth - b.width - 8, r.left + r.width / 2 - b.width / 2)) + "px";
        this.box.style.top = Math.max(8, above ? r.top - b.height - 8 : Math.min(innerHeight - b.height - 8, r.bottom + 8)) + "px";
    }
}
