# Simulator page protocol, version 1

Between `toy-sim` and the page it serves ([ADR 0010](../adr/0010-one-interface-for-both-simulators.md)). Code: `toy/backends/sim/src/sim_ui_server.*` (transport), `sim_page.*` and `sdl_window.cpp` (messages), `toy/backends/sim/ui/desktop.js` (page). Both ends ship in one executable, so there is no version negotiation: a page that reconnects to a restarted simulator reloads itself.

- `http://127.0.0.1:8770/` serves the page (`--ui-port`; another free port when it is taken). `ws://…/ws` is the connection. `Host` must be the server's own address and `Origin` its own page, else 403. A program connects to `ws://…/ws?tool`: it gets the messages but no pictures, and does not count as an open window, so its leaving does not end the simulator.
- Text messages are JSON objects with the type in `t`. Binary messages are pictures.

## Simulator to page

| `t` | Fields | When |
|---|---|---|
| `hello` | | First, then every line so far, `info` and `live` |
| `line` | `n` (1, 2, …), `who` (`toy`, `child`, `llm`), `text`, `source`, `saidId` | Each line of the conversation |
| `live` | `mode`, `mood`, `moodLevel` (0 to 1), `muted`, `micOn`, `level` (0 to 1); for a character that the page draws: `bit`, `bitPhase`, `mouthOpen`, `mouthWide` (0 round to 1 wide), `hearLevel`, `songBeat` (-1 without a song), `awaiting` | On change, at most every 80 ms |
| `info` | Settings, voices, `looks`, `llm` (health), `history` (turns), `memory`, `marks`, `cloud`, battery and the rest | On change, at most every 0.5 s, and right after a request |
| `notice` | `text` | A short message to show |
| `scenario`, `scenarios` | [Scenario runs](scenario-run-v1.md) | While written conversations play; the answer to `scenarios` |
| `marked` | `request`, `ok`, `text` | The answer to `mark` |
| `perf` | `request`, `on`, `rows` ([Performance log](perf-log-v1.md)) | The answer to `perf` |
| `state` | `request`, `ok`, `text` (the file, or why not), `about` ([what is in it](toy-state-v1.md#about) or null) | The answer to `state` |
| `llm-tested` | `request`, `status` (0: no answer), `text` (the model list as the server sent it, or the reason) | The answer to `llm-test` |
| `llm-used` | `request`, `ok`, `text` | The answer to `llm-use` |

`info.llmChoice` is `{use, base, model, first, firstModel, hasKey}`, where `use` is `own` or `online` (the default models), `first` names the default provider asked first (empty: the usual order) and `firstModel` one of its models (empty: the best of its list). It is missing when the models cannot be changed. The key itself is never sent to the page. `info.llmDefaults` is the health of the default models, in the form of `llm`, also while another server is in use.

A picture: byte 0 is 1, byte 1 is 1 for a round display, bytes 2 to 5 are width and height (16 bit, little-endian), bytes 6 and 7 are 0, then RGBA pixels. The page sends the text `ok` when it has drawn it, and only then gets the next one, so a hidden or slow page costs nothing. 3D characters are 480 to 1200 pixels wide on the graphics chip and 480 on the processor; the drawn face has the simulated display's own size.

## Page to simulator

| `t` | Fields |
|---|---|
| `talk` | `on`: squeeze or release |
| `stop`, `restart`, `sync` | |
| `quit` | Ends the simulator; memory and marks are saved. Sent by [`smart-toy`](../commands.md) |
| `check-llm` | `defaults` (true: look at the default models, whichever ones are in use) |
| `mute` | `on` |
| `llm-test`, `llm-use` | `request`, `use`, `base`, `model`, `first`, `firstModel`, `key`, `keepKey` (with an empty `key`: use the saved one, only for the address it was saved with) |
| `say` | `text`: as if the child said it |
| `tap` | `x`, `y` (0 to 1 on the picture) |
| `hand` | `do` (`down`, `move`, `up`), `x`, `y`: stroke or turn |
| `view` | `size`: device pixels of the picture's place |
| `set` | `id`, `value`: one setting, ids as in `info` |
| `mark` | `request`, `kind` (`mark`, `comment`, `general`), `category`, `line` (its `n`, 0: none), `lineText`, `lineRole` (used when the line is from an earlier run), `at` (when Mark was pressed), `text`, `better`, `shotThen`, `shotNow`, `shotWindow` (JPEG data URLs up to 300 KB), `userAgent`, `screen`, `ui` |
| `scenarios` | [Scenario runs](scenario-run-v1.md) |
| `perf` | `request`, `days`: rows of the performance log |
| `state` | `request`, `do` (`save`, `look`, `load`, `undo`, `undoable`, `stats`, `forget`), `text` (the file), `asIfNow`: [the toy as a file](toy-state-v1.md) |
| `note` | `do` (`toggle`, `delete`), `index`, `line`: one of the saved marks |
