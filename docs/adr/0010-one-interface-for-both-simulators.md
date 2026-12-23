# ADR 0010 · One interface for both simulators

- **Status:** Accepted (December 23, 2026): the owner asked for the same interface in all simulators with shared components. They were first planned for his `tools` repository; the same day he decided to keep them in this one. The way to get there (below) was chosen while building.
- **Deciders:** project owner
- **Related:** [ADR 0002 simulator](0002-toy-simulator.md), [ADR 0004 hosted simulator](0004-hosted-simulator.md), [page protocol](../protocols/sim-ui-v1.md), [web/README.md](../../web/README.md), [toy/README.md](../../toy/README.md)

## Context

The desktop simulator drew its panel by hand with SDL: about 2,900 lines, controlled by some forty keys. The hosted one was an HTML page. The two had different controls, words and marks, and every change had to be made twice. The owner asked for similar interfaces, the toy at 480×480 or larger, main controls that never scroll away, separate help and settings, hints, grouped indicators, tap-to-talk, typing above the log, and a mark on any line or none with a picture of the window.

## Options

1. **One web page for both (chosen).** `toy-sim` serves the page on the loopback address and opens it as a window of its own. One implementation of every control; accessible text, IME and phone layouts come with the browser. Cost: the toy's picture travels to the page, and the PC needs a browser.
2. **Two implementations of one design.** No browser needed, but SDL has no text layout, form controls or accessibility, and the two would drift apart again.
3. **An embedded web view (WebView2, WKWebView, WebKitGTK).** A real window without a browser, but three different libraries to build and ship. Option 1 can move here later without changing the page.

## Decision

- `sim-ui/` in this repository: the interface as framework-free TypeScript. It knows nothing about toys. Built files are copied to `web/public/sim-ui/` with `web/sync-sim-ui.sh` and never edited there; CI checks that the copy is current.
- `web/public/toy-ui.js`: the toy's words, reasons for a mark, looks and indicators, used by both simulators.
- `web/public/app.js` connects the page to the WebAssembly toy; `toy/backends/sim/ui/desktop.js` connects it to `toy-sim`. The files are built into the executable.
- On the desktop the microphone, recognition, voice and drawing stay native. The page only shows and asks.
- The earlier window stays as `toy-sim --classic-window`.

## Consequences

- A change to a control is made once, in `sim-ui/`, then synced.
- Only this computer can connect: the server listens on 127.0.0.1 and checks `Host` and `Origin`. Another program running as the same user could still connect.
- Closing the page's window ends `toy-sim` after five seconds.
- The desktop keyboard shortcuts (F1 to F12 and letters) work in the classic window only. The page has Space for talking and buttons or settings for the rest. The classic window alone still has the test-only keys (character bits, step through moods, save the screen as PNG).
- Uncompressed pictures: 480×480 at 30 a second is about 28 MB/s over loopback. Nothing leaves the PC.
