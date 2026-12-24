// The toy's side of the scenario panel (sim-ui/, ADR 0014), the same in both
// simulators: the written conversations and the words around them. How a run is
// started and where the records are kept is the simulator's (host).
import { ScenarioPanel } from "./sim-ui/index.js";
import { h } from "./sim-ui/dom.js";
import { ABOUT_RU, SCENARIO, SHEET } from "./toy-hints.js";
import { choices, LOOKS } from "./toy-ui.js";

const KNOWN = {
  ru: { child: "Маша", toy: "Пушок", age: 5, colour: "blue", animal: "котики" },
  en: { child: "Emma", toy: "Bubbles", age: 5, colour: "blue", animal: "cats" },
};

// The report is on the hosted simulator, for the desktop one too.
const REPORT = "https://smart-toy-sim.atsyg-feedme.workers.dev/report/";

// Public, like the whole project: a person without an account can read it.
const FORMAT = "https://github.com/a-tsygankov/smart-toy/blob/main/docs/protocols/story-v1.md";

/**
 * host: ScenarioHost of sim-ui/src/scenarios.ts; conversation(): { lang, lines } said in this window.
 * Returns the sheet for SimUi and the panel.
 */
export async function scenarioLab({ host, conversation, ownHint }) {
  const file = await (await fetch("/scenarios.json")).json();
  const panel = new ScenarioPanel({
    storageKey: "toy.lab", host, groups: file.groups, scenarios: file.scenarios, abouts: Object.fromEntries(file.scenarios.map((s) => [s.id, { en: s.about, ru: ABOUT_RU[s.id] }])), conversation, ownHint, storyFormat: FORMAT,
    person: "Child", device: "Toy", langs: choices(LOOKS.lang), knownProfile: (lang) => KNOWN[lang] ?? KNOWN.ru,
    special: [
      { id: "toy", label: "As the toy chooses", hint: SCENARIO.toy },
      { id: "script", label: "No model", hint: SCENARIO.script },
    ],
  });
  panel.node.append(h("p", {}, h("a", { href: REPORT, target: "_blank", rel: "noopener", hint: SCENARIO.report }, "Problems found so far, and which are fixed")));
  return { panel, sheet: { id: "scenarios", title: "Conversations", hint: SHEET.scenarios, icon: "compare", content: panel.node, wide: true, onOpen: () => panel.opened() } };
}
