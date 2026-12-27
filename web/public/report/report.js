// The report of what the written conversations found (/report/).
import { setHint } from "/sim-ui/hint.js";
import { Hints } from "/sim-ui/hints.js";
import { REPORT, REPORT_ITEM } from "/toy-hints.js";
import { CAUSES, evidence, fixFrom, fixLink, fixName, groups, missing, results, shortModel } from "./model.js";

const $ = (s) => document.querySelector(s);
function el(tag, props = {}, ...children) {
  const { hint, ...rest } = props, e = Object.assign(document.createElement(tag), rest);
  setHint(e, hint);
  e.append(...children.filter((c) => c !== null && c !== ""));
  return e;
}
const day = (iso) => new Date(iso).toLocaleDateString("en", { day: "numeric", month: "long" });

async function api(path = "", method = "GET", body) {
  const r = await fetch("/api/findings" + path, { method, headers: body ? { "content-type": "application/json" } : {}, body: body && JSON.stringify(body) });
  if (r.status === 401) location.href = "/login?next=/report/";
  const v = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(v.error || `the server answered ${r.status}`);
  return v;
}

async function change(f, status, fixed_in = "") {
  let said = "";
  try { await api("/" + encodeURIComponent(f.id), "PATCH", { status, fixed_in, base: f.changed_at }); }
  catch (e) { said = "Not changed: " + e.message; }
  await load();
  if (said) $("#problem").textContent = said;
}

function models(list) {
  return list.length ? el("p", { className: "dim" }, el("span", { hint: REPORT_ITEM.models, tabIndex: -1 }, list.map((m) => `${shortModel(m.model)} ${m.good} of ${m.tries}`).join(", "))) : "";
}

function result(e) {
  const p = el("p", { className: "result" }, el("span", { hint: REPORT_ITEM.tries, tabIndex: -1 }, e.text));
  p.dataset.state = e.state;
  return p;
}

function item(f, found) {
  const e = evidence(f, found), row = el("div", { className: "row" });
  const button = (text, hint, go) => el("button", { type: "button", hint, onclick: go }, text);
  if (f.status === "open") {
    row.append(button("Mark as fixed", REPORT_ITEM.fix, () => {
      const where = el("input", { placeholder: "PR number, if there is one", maxLength: 300, hint: REPORT_ITEM.where });
      where.setAttribute("aria-label", "Fixed in");
      row.replaceChildren(where, button("Save", REPORT_ITEM.saveFix, () => change(f, "fixed", fixFrom(where.value))), button("Cancel", REPORT_ITEM.cancel, load));
      where.focus();
    }), button("Not a problem", REPORT_ITEM.drop, () => change(f, "dropped")));
  } else row.append(button("Open again", REPORT_ITEM.reopen, () => change(f, "open")));
  const link = fixLink(f.fixed_in);
  const state = f.status === "open" ? `${CAUSES[f.cause] ?? f.cause}. Found ${day(f.created_at)}.`
    : `${f.status === "fixed" ? "Fixed" : "Set aside"} ${day(f.changed_at)}`;
  return el("li", {}, el("h3", {}, f.title),
    f.line ? el("p", { className: "said" }, "Child: " + f.line) : "",
    f.detail ? el("p", {}, f.detail) : "",
    e.text ? result(e) : "", models(e.models),
    el("p", { className: "dim" }, state, f.status === "open" ? "" : link ? " in " : f.fixed_in ? " in " + f.fixed_in : ` by ${f.changed_by}`, link ? el("a", { href: link }, fixName(link)) : "", f.status === "open" ? "" : "."),
    row);
}

function fill(id, nodes) {
  $(id).hidden = !nodes.length;
  $(id + " ul").replaceChildren(...nodes);
}

let tied = null; // the line a new problem is about
async function load() {
  try {
    const data = await api(), found = results(data.lines), g = groups(data.findings);
    $("#problem").textContent = "";
    $("#summary").textContent = `${g.open.length} open, ${g.fixed.length} fixed.`;
    const list = (of) => of.map((f) => item(f, found));
    fill("#open", list(g.open));
    fill("#fixed", list(g.fixed));
    fill("#dropped", list(g.dropped));
    fill("#missing", missing(data.findings, found).map((r) => el("li", {}, el("p", { className: "said" }, "Child: " + r.line), el("p", { className: "dim" }, r.title),
      el("p", {}, el("span", { hint: REPORT_ITEM.tries, tabIndex: -1 }, `${r.good} of ${r.tries} tries went well`)), models(r.models),
      el("div", { className: "row" }, el("button", { type: "button", hint: REPORT_ITEM.add, onclick: () => {
        tied = r;
        $("#tied").hidden = false;
        $("#tied").textContent = `About the line “${r.line}” in “${r.title}”.`;
        $("#add").open = true;
        $("#add input").focus();
      } }, "Add to the report")))));
  } catch (e) { $("#problem").textContent = "The report could not be read: " + e.message; }
}

// On or off and the language: as chosen in the simulator's settings.
for (const [where, hint] of Object.entries(REPORT)) setHint($(where), hint);
new Hints(document.body, "toy.ui");
for (const [value, text] of Object.entries(CAUSES)) $("#add select").append(el("option", { value }, text));
$("#add form").addEventListener("submit", async (e) => {
  e.preventDefault();
  const form = e.target, v = Object.fromEntries(new FormData(form));
  try {
    await api("", "POST", { ...v, scenario: tied?.scenario ?? "", line: tied?.line ?? "" });
    form.reset();
    tied = null;
    $("#tied").hidden = true;
    $("#add").open = false;
    await load();
  } catch (err) { $("#problem").textContent = "Not added: " + err.message; $("#problem").scrollIntoView({ block: "center" }); }
});
load();
