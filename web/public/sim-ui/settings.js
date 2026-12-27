import { h, keep } from "./dom.js";
import { withChoices } from "./hint.js";
const shape = (groups) => JSON.stringify(groups.map((g) => [g.id, g.title, g.hint, g.items.map((i) => [i.id, i.kind, i.label, i.hint, i.options, i.min, i.max, i.step, i.href])]));
/** The settings as collapsible groups. Values refresh in place, so an open list or a slider being dragged is left alone. */
export class SettingsView {
    change;
    storageKey;
    node = h("div", { class: "su-settings" });
    last = "";
    refresh = new Map();
    constructor(change, storageKey) {
        this.change = change;
        this.storageKey = storageKey;
    }
    show(groups) {
        const now = shape(groups);
        if (now !== this.last) {
            this.last = now;
            this.refresh.clear();
            this.node.replaceChildren(...groups.map((g) => this.group(g)));
        }
        for (const g of groups)
            for (const s of g.items)
                this.refresh.get(s.id)?.(s);
    }
    group(g) {
        const key = `${this.storageKey}.group.${g.id}`, saved = keep.get(key);
        const box = h("details", { class: "su-group", open: saved ? saved === "1" : g.open }, h("summary", { hint: g.hint }, g.title), h("div", { class: "su-fields" }, ...g.items.map((s) => this.field(s))));
        box.addEventListener("toggle", () => keep.set(key, box.open ? "1" : "0"));
        return box;
    }
    field(s) {
        const id = "su-set-" + s.id.replace(/[^\w-]/g, "_"), hint = withChoices(s.hint, s.options);
        if (s.kind === "link")
            return h("a", { class: "su-field su-link", href: s.href, hint }, s.label);
        if (s.kind === "button") {
            const b = h("button", { type: "button", class: "su-button", hint, onclick: () => this.change(s.id, true) }, s.label);
            this.refresh.set(s.id, (n) => { b.disabled = !!n.disabled; });
            return h("div", { class: "su-field" }, b);
        }
        if (s.kind === "info") {
            const v = h("span", { class: "su-value" });
            this.refresh.set(s.id, (n) => { v.textContent = String(n.value ?? ""); });
            return h("div", { class: "su-field" }, h("span", { hint }, s.label), v);
        }
        if (s.kind === "toggle") {
            const box = h("input", { type: "checkbox", id, role: "switch", onchange: () => this.change(s.id, box.checked) });
            this.refresh.set(s.id, (n) => { box.checked = n.value === true; box.disabled = !!n.disabled; });
            return h("label", { class: "su-field su-toggle", for: id, hint }, h("span", {}, s.label), box);
        }
        if (s.kind === "range") {
            const out = h("output", { class: "su-value", for: id }), slider = h("input", { type: "range", id, min: s.min, max: s.max, step: s.step ?? 1 });
            const say = () => { out.textContent = slider.value + (s.unit ?? ""); };
            let held = false;
            slider.addEventListener("input", () => { held = true; say(); this.change(s.id, Number(slider.value)); });
            slider.addEventListener("change", () => { held = false; });
            this.refresh.set(s.id, (n) => { if (!held) {
                slider.value = String(n.value ?? 0);
                say();
            } slider.disabled = !!n.disabled; });
            return h("label", { class: "su-field su-range", for: id, hint }, h("span", {}, s.label), out, slider);
        }
        const list = h("select", { id }, ...(s.options ?? []).map((o) => h("option", { value: o.value }, o.label)));
        list.addEventListener("change", () => this.change(s.id, list.value));
        this.refresh.set(s.id, (n) => { if (document.activeElement !== list || list.value === String(n.value))
            list.value = String(n.value ?? ""); list.disabled = !!n.disabled; });
        list.addEventListener("change", () => list.blur());
        return h("label", { class: "su-field", for: id, hint }, h("span", {}, s.label), list);
    }
}
