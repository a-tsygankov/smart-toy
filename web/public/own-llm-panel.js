// The "Language model" sheet: the online models or the reviewer's own server.
import { h } from "./sim-ui/dom.js";
import { loadChoice, parseAddress, saveChoice, testServer } from "./own-llm.js";

/** Returns { open() }. onSaved runs after the choice was written. */
export function ownLlmPanel(storage, onSaved) {
  const radio = (value, label) => {
    const input = h("input", { type: "radio", name: "llm-use", value, onchange: show });
    return { input, node: h("label", { class: "llm-choice" }, input, h("span", {}, label)) };
  };
  const field = (label, attrs) => {
    const input = h("input", { autocomplete: "off", autocapitalize: "off", spellcheck: "false", ...attrs });
    return { input, node: h("label", { class: "llm-field" }, h("span", {}, label), input) };
  };
  const online = radio("online", "Online models"), own = radio("own", "My own server");
  const names = h("datalist", { id: "llm-models" });
  const address = field("Address", { type: "text", inputmode: "url", placeholder: "http://192.168.1.20:11434" });
  const model = field("Model (empty: the toy picks one)", { type: "text", list: "llm-models" });
  const key = field("API key (only if your server needs one)", { type: "password", autocomplete: "new-password" });
  const result = h("p", { class: "llm-result", role: "status" });
  const test = h("button", { type: "button", class: "su-button", onclick: runTest }, "Test");
  const details = h("div", { class: "llm-own" }, address.node, model.node, names, key.node, test,
    h("p", { class: "llm-note" }, "For any server with the OpenAI-style API: Ollama, LM Studio, llama.cpp, vLLM. The browser may ask to reach your local network: allow it. " +
      "The address and key stay in this browser. If your server does not answer, the toy uses its own script, not the online models. " +
      "When you mark a line, the last model answers are saved with it for the reviewers."));
  const save = h("button", { type: "submit", class: "su-button" }, "Save and reload the toy");
  const form = h("form", { class: "llm-form", onsubmit: submit }, online.node, own.node, details, result, save);
  const dialog = h("dialog", { class: "su-sheet", "aria-label": "Language model" },
    h("header", {}, h("h2", {}, "Language model"), h("button", { type: "button", class: "su-button", onclick: () => dialog.close() }, "Close")),
    h("div", { class: "su-sheet-body" }, form));
  document.body.append(dialog);

  function show() { details.hidden = !own.input.checked; say(""); }
  function say(text, level = "") { result.textContent = text; result.dataset.level = level; }
  // What is in the boxes, or null after saying what is wrong.
  function read() {
    const { base, error } = parseAddress(address.input.value);
    if (own.input.checked && error) { say(error, "bad"); address.input.focus(); return null; }
    return { use: own.input.checked ? "own" : "online", base: base ?? "", model: model.input.value.trim(), key: key.input.value.trim() };
  }
  async function runTest() {
    const choice = read();
    if (!choice) return;
    test.disabled = true;
    say("Asking your server…");
    const r = await testServer(choice, location.origin);
    test.disabled = false;
    names.replaceChildren(...r.models.map((value) => h("option", { value })));
    say(r.message + (r.models.length ? "\n" + r.models.join("\n") : ""), r.ok ? "ok" : "bad");
  }
  async function submit(e) {
    e.preventDefault();
    const choice = read();
    if (!choice) return;
    try { saveChoice(storage, choice); } catch { say("This browser did not let the page save the choice.", "bad"); return; }
    save.disabled = true;
    await onSaved();
  }
  return {
    open() {
      const c = loadChoice(storage);
      online.input.checked = c.use !== "own";
      own.input.checked = c.use === "own";
      address.input.value = c.base;
      model.input.value = c.model;
      key.input.value = c.key;
      show();
      dialog.showModal();
    },
  };
}
