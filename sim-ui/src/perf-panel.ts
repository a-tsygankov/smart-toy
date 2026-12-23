import { h } from "./dom.js";
import { PERF } from "./hint-words.js";
import { ORIGINS, perfCover, perfReports, perfTables, perfText } from "./perf.js";
import type { PerfReport, PerfRow } from "./perf.js";

export interface PerfHost {
  /** The rows of the last days, in any order. A rejection's message is shown. */
  rows(days: number): Promise<PerfRow[]>;
}

const PERIODS: [number, string][] = [[1, "Last 24 hours"], [7, "Last 7 days"], [30, "Last 30 days"]];

/** The sheet with the performance report. */
export class PerfPanel {
  readonly node: HTMLElement;
  private readonly body = h("div", { "aria-live": "polite" });
  private readonly period: HTMLSelectElement;
  private readonly copy = h("button", { type: "button", class: "su-button", disabled: true, hint: PERF.copy, onclick: () => void this.copyText() }, "Copy as text");
  private text = "";
  private asked = 0;

  /** notes: how this simulator measures, and what it cannot. */
  constructor(private readonly host: PerfHost, notes: string[]) {
    this.period = h("select", { "aria-label": "Period", hint: PERF.period, onchange: () => void this.opened() }, ...PERIODS.map(([days, label]) => h("option", { value: days, selected: days === 7 }, label)));
    this.node = h("div", { class: "su-lab su-perf" },
      h("div", { class: "su-perf-bar" }, this.period, h("button", { type: "button", class: "su-button", hint: PERF.refresh, onclick: () => void this.opened() }, "Refresh"), this.copy),
      this.body,
      h("details", {}, h("summary", { hint: PERF.how }, "How this is measured"), h("ul", {}, ...notes.map((n) => h("li", {}, n)))));
  }

  /** The sheet was opened, or something else to show was chosen: asks again. */
  async opened(): Promise<void> {
    const asked = ++this.asked, days = Number(this.period.value), since = new Date(Date.now() - days * 86400_000).toISOString();
    this.copy.disabled = true;
    if (!this.body.childElementCount) this.body.replaceChildren(h("p", { class: "su-small" }, "Loading…"));
    try {
      const rows = await this.host.rows(days);
      if (asked !== this.asked) return;
      const reports = perfReports(rows, since);
      this.text = perfText(reports);
      this.copy.disabled = !reports.length;
      this.body.replaceChildren(...(reports.length ? reports.map((r) => this.report(r)) : [h("p", {}, "Nothing measured in this period yet. The first figures come a few seconds after the start.")]));
    } catch (e) {
      if (asked === this.asked) this.body.replaceChildren(h("p", { class: "su-problem", role: "alert" }, "Could not load the log: " + (e instanceof Error ? e.message : String(e))));
    }
  }

  private report(r: PerfReport): HTMLElement {
    return h("section", {},
      h("h3", {}, ORIGINS[r.origin] ?? r.origin), h("p", { class: "su-small" }, perfCover(r)),
      r.watch.length ? h("div", { class: "su-perf-watch" }, h("strong", { hint: PERF.watch }, "Stands out"), h("ul", {}, ...r.watch.map((w) => h("li", {}, w)))) : h("p", {}, "Nothing stands out."),
      ...perfTables(r).map((t) => h("div", {},
        h("div", { class: "su-lab-scroll", tabindex: 0, role: "group", "aria-label": t.title }, h("table", { class: "su-lab-table" }, h("caption", {}, t.title),
          h("thead", {}, h("tr", {}, ...t.head.map((x, i) => h("th", { scope: "col" }, h("span", { hint: t.headHints[i] }, x))))),
          h("tbody", {}, ...t.rows.map((row, n) => h("tr", {}, ...row.map((x, i) => (i ? h("td", {}, x) : h("th", { scope: "row" }, h("span", { hint: t.rowHints?.[n] }, x))))))))),
        t.note ? h("p", { class: "su-small" }, t.note) : "")));
  }

  private async copyText(): Promise<void> {
    let done = true;
    try { await navigator.clipboard.writeText(this.text); } catch { done = false; }
    this.copy.textContent = done ? "Copied" : "Copying is blocked here";
    setTimeout(() => { this.copy.textContent = "Copy as text"; }, 2500);
  }
}
