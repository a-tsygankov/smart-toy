// The "Language model" sheet of both simulators: the usual models or your own server.
import { h } from "./sim-ui/dom.js";
import { LLM } from "./toy-hints.js";
import { parseAddress } from "./own-llm.js";

/**
 * Returns { open(), refresh(): show the usual models as they are now }.
 * o: { usual: the usual models' name, lines() -> each of them in words, check(): ask how they are,
 *      now() -> which one answers at the moment, in words,
 *      picks() -> [{ name, text, ready }] when one of them can be asked first, note, saveLabel,
 *      load() -> { use, base, model, first, hasKey }, hasKey: a key is saved but never shown,
 *      test(choice) -> { ok, message, models }, save(choice): rejects with what went wrong }
 * A choice also has keepKey: use the saved key with the address it was saved for.
 */
export function ownLlmPanel(o) {
  const radio = (value, label, hint) => {
    const input = h("input", { type: "radio", name: "llm-use", value, onchange: show });
    return { input, node: h("label", { class: "llm-choice", hint }, input, h("span", {}, label)) };
  };
  const field = (label, hint, attrs) => {
    const input = h("input", { autocomplete: "off", autocapitalize: "off", spellcheck: "false", ...attrs });
    return { input, node: h("label", { class: "llm-field", hint }, h("span", {}, label), input) };
  };
  const online = radio("online", o.usual, LLM.usual), own = radio("own", "My own server", LLM.own);
  const usualList = h("ol", { class: "llm-usual" });
  const pickList = h("div", { role: "radiogroup", "aria-label": "Ask first" });
  const inUse = h("p", { class: "llm-now", role: "status" });
  let first = "";
  const names = h("datalist", { id: "llm-models" });
  const address = field("Address", LLM.address, { type: "text", inputmode: "url", placeholder: "http://192.168.1.20:11434", oninput: () => showKey() });
  const model = field("Model (empty: the toy picks one)", LLM.model, { type: "text", list: "llm-models" });
  const key = field("API key (only if your server needs one)", LLM.key, { type: "password", autocomplete: "new-password" });
  const forget = h("button", { type: "button", class: "su-button", hint: LLM.forget, onclick: () => { keepKey = false; showKey(); } }, "Forget the saved key");
  let keepKey = false, saved = {};
  const result = h("p", { class: "llm-result", role: "status" });
  const test = h("button", { type: "button", class: "su-button", hint: LLM.test, onclick: runTest }, "Test");
  const details = h("div", { class: "llm-own" }, address.node, model.node, names, key.node, forget, test,
    h("p", { class: "llm-note" }, "For any server with the OpenAI-style API: Ollama, LM Studio, llama.cpp, vLLM. " + o.note +
      " If your server does not answer, the toy uses its own script, not the " + o.usual.toLowerCase() + ". " +
      "When you mark a line, the last model answers are saved with it for the reviewers."));
  const save = h("button", { type: "submit", class: "su-button", hint: LLM.save }, o.saveLabel);
  const form = h("form", { class: "llm-form", onsubmit: submit }, online.node,
    h("div", { class: "llm-usual-box" }, h("p", { class: "llm-note" }, "Tried in this order; the first that answers is used."), inUse, usualList, pickList), own.node, details, result, save);
  const dialog = h("dialog", { class: "su-sheet", "aria-label": "Language model" },
    h("header", {}, h("h2", {}, "Language model"), h("button", { type: "button", class: "su-button", hint: LLM.close, onclick: () => dialog.close() }, "Close")),
    h("div", { class: "su-sheet-body" }, form));
  document.body.append(dialog);

  function showKey() { forget.hidden = !keepKey; key.input.placeholder = !keepKey ? "" : sameServer() ? "Saved. Type to replace it" : "The saved key is for the other address"; }
  function sameServer() { return parseAddress(address.input.value).base === saved.base; }
  function show() { details.hidden = !own.input.checked; say(""); }
  let shown = "";
  function refresh() {
    const nowText = o.now?.() ?? "";
    if (inUse.textContent !== nowText) inUse.textContent = nowText;
    inUse.hidden = !nowText;
    const picks = o.picks?.() ?? [];
    const lines = picks.length ? [] : o.lines(), now = JSON.stringify([picks, lines, first]);
    if (now === shown) return;
    shown = now;
    const focused = pickList.contains(document.activeElement) ? document.activeElement.value : null;
    const pick = (value, text, ready) => h("label", { class: "llm-choice", hint: value ? LLM.pick : LLM.auto },
      h("input", { type: "radio", name: "llm-first", value, checked: value === first, disabled: !ready && value !== first,
        onchange() { first = value; online.input.checked = true; show(); refresh(); } }), h("span", {}, text));
    const known = picks.some((p) => p.name === first);
    if (picks.length && !known) first = "";
    pickList.replaceChildren(...(picks.length ? [pick("", "Automatic: the usual order", true), ...picks.map((p) => pick(p.name, "Ask first: " + p.text, p.ready))] : []));
    if (focused !== null) [...pickList.querySelectorAll("input")].find((i) => i.value === focused)?.focus();
    usualList.hidden = picks.length > 0;
    usualList.replaceChildren(...lines.map((text) => h("li", {}, text)));
  }
  function say(text, level = "") { result.textContent = text; result.dataset.level = level; }
  // What is in the boxes, or null after saying what is wrong.
  function read() {
    // Back to the usual models: the server saved before stays for the next time.
    if (!own.input.checked) return { use: "online", base: saved.base ?? "", model: saved.model ?? "", key: "", keepKey, first };
    const { base, error } = parseAddress(address.input.value);
    if (error) { say(error, "bad"); address.input.focus(); return null; }
    return { use: "own", base, model: model.input.value.trim(), key: key.input.value.trim(), keepKey, first };
  }
  async function runTest() {
    const choice = read();
    if (!choice) return;
    test.disabled = true;
    say("Asking your server…");
    let r;
    try { r = await o.test(choice); } catch (e) { r = { ok: false, message: e.message, models: [] }; }
    test.disabled = false;
    names.replaceChildren(...r.models.map((value) => h("option", { value })));
    say(r.message + (r.models.length ? "\n" + r.models.join("\n") : ""), r.ok ? "ok" : "bad");
  }
  async function submit(e) {
    e.preventDefault();
    const choice = read();
    if (!choice) return;
    save.disabled = true;
    try { await o.save(choice); dialog.close(); } catch (e) { say(e.message, "bad"); }
    save.disabled = false;
  }
  return {
    refresh,
    open() {
      const c = saved = o.load();
      online.input.checked = c.use !== "own";
      own.input.checked = c.use === "own";
      address.input.value = c.base;
      model.input.value = c.model;
      key.input.value = "";
      keepKey = !!c.hasKey;
      first = c.first ?? "";
      showKey();
      show();
      refresh();
      o.check?.();
      dialog.showModal();
    },
  };
}
