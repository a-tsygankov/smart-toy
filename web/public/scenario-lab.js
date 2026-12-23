// The toy's side of the scenario panel (sim-ui/, ADR 0014), the same in both
// simulators: the written conversations and the words around them. How a run is
// started and where the records are kept is the simulator's (host).
import { ScenarioPanel } from "./sim-ui/index.js";
import { choices, LOOKS } from "./toy-ui.js";

const KNOWN = {
  ru: { child: "Маша", toy: "Пушок", age: 5, colour: "blue", animal: "котики" },
  en: { child: "Emma", toy: "Bubbles", age: 5, colour: "blue", animal: "cats" },
};

/**
 * host: ScenarioHost of sim-ui/src/scenarios.ts; conversation(): { lang, lines } said in this window.
 * Returns the sheet for SimUi and the panel.
 */
export async function scenarioLab({ host, conversation, ownHint }) {
  const file = await (await fetch("/scenarios.json")).json();
  const panel = new ScenarioPanel({
    storageKey: "toy.lab", host, groups: file.groups, scenarios: file.scenarios, conversation, ownHint,
    person: "Child", device: "Toy", langs: choices(LOOKS.lang), knownProfile: (lang) => KNOWN[lang] ?? KNOWN.ru,
    special: [
      { id: "toy", label: "As the toy chooses", hint: "The providers in the toy's own order, each stepping in when the one before does not answer." },
      { id: "script", label: "No model", hint: "Only the toy's own rules and lines. Shows what a model adds." },
    ],
  });
  return { panel, sheet: { id: "scenarios", title: "Conversations", hint: "Play written conversations with different models and compare how the toy does.", icon: "compare", content: panel.node, wide: true, onOpen: () => panel.opened() } };
}
