# sim-ui

The interface of a talking device's simulator: the device's picture, a talk button that is held or tapped, Stop, Mute and Mark, a strip of indicators that stays in view, typing above a scrolling conversation, settings, help, popup hints and a form for marks with a picture of the window. TypeScript, no framework, no runtime dependency.

It knows nothing about a particular device. The simulator supplies the words, the settings and the picture, and gets a callback for each control. Used by the hosted and the desktop simulator ([ADR 0010](../docs/adr/0010-one-interface-for-both-simulators.md)).

```ts
import { SimUi } from "./sim-ui/index.js"; // with sim-ui.css in the page

const ui = new SimUi(document.body, {
  title: "Robot simulator", version: "1.0.0", storageKey: "robot.ui", noteMax: 500,
  topics: [{ id: "bug", label: "Something broke", on: ["none", "device"] }],
  help: [{ title: "Talking", items: [["Hold to talk", "Hold, speak, let go."]] }],
  textPlaceholder: "Type what the person says", restartHint: "The robot forgets everything.",
  talk: { begin() {}, async end() {}, cancel() {} },
  onText(text) {}, onStop() {}, onMute(on) {}, onSetting(id, value) {},
  async onMark(draft) { return "Saved."; },
});
ui.stage.append(canvas);
ui.addLine({ id: "1", role: "device", who: "Robot", text: "Hello!" });
```

`src/types.ts` documents every option. `demo/` is a complete example: `npm run build`, then serve this folder and open `/demo/`.

## Parts

| File | What |
|---|---|
| `ui.ts` | `SimUi`: the layout and the controls |
| `talk.ts` | `TalkController`: hold or tap, and how long to listen after the release |
| `speech.ts` | `SpeechTurn`: one turn of the browser's speech recognition; restarts it when it ends early (iPhone) and joins the parts |
| `mark.ts`, `capture.ts` | The mark form and the picture of the window |
| `draft.ts` | The mark that is not sent yet: kept in `localStorage` with every letter |
| `scenarios.ts`, `runs.ts` | `ScenarioPanel`: choose written conversations and models, run them, compare; the comparing itself, without a page |
| `perf.ts`, `perf-panel.ts` | The performance report from log rows, without a page; `PerfPanel`: shows it |
| `hint.ts`, `hints.ts`, `hint-words.ts` | Popup hints: what one is, how it is shown, and the interface's own words in English and Russian |
| `settings.ts`, `dom.ts` | Settings from a list, small helpers |

## Behaviour to keep

- The page itself never scrolls, only the conversation and the sheets do. Checked at 1200×880, 1024×700, 390×844, 375×667 and 844×390.
- The picture is at least 480 px wide on a desktop.
- The enlarge button gives the picture the width of a phone's screen (or its height, when that is less). The caption, the talk button, Stop, Mute and Mark stay; Escape or the same button goes back to the conversation where it was. It is not remembered between visits.
- A mark that is being written is only lost by sending or discarding it.
- Everything that can be pressed, and every table header, has a hint in both languages: `hint: { en, ru }` in `h()`, or `setHint`. Repeated ones inside a list or table get `tabindex: -1`, so Tab does not stop at each.
- Colour is never the only sign: indicators differ in shape too.
- `--su-*` custom properties in `sim-ui.css` carry the look, light and dark.

## Development

```bash
npm ci && npm run build && npm test
```

`dist/` is not committed. `web/sync-sim-ui.sh` builds it and refreshes the committed copy in `web/public/sim-ui/`, which both simulators use. Raise the version in `package.json` with every change that a user of it would notice.
