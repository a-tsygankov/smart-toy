# Own LLM Server Implementation Plan

**Goal:** Let the hosted simulator use an OpenAI-compatible server on the reviewer's network.

**Architecture:** The WebAssembly brain proxies requests for a placeholder host to the page's main thread, which calls the real server with `fetch`.

**Spec:** [design](../specs/2026-12-22-own-llm-server-design.md)

## Global Constraints

- UI version 0.6.0 in `app.js` and `version.json`.
- No change inside `web/public/sim-ui/` (a copy of the shared package).
- The address and key never reach the Worker, C++ or a comment.

## Review Focus

- Address pasted as `192.168.1.5:11434`, with `/v1`, or with the whole chat URL: accepted.
- Server off, CORS refused or prompt denied: a clear message, no hang.
- Broken saved settings: the page still starts, with online models.
- A redirect: refused, so the key cannot travel to another host.
- Slow model: the timeout ends the request and the toy carries on.

## Tasks

- [x] **1. `own-llm.js`** with `web/test/own-llm.test.mjs`: `parseAddress(text)`,
  `loadChoice(storage)`, `saveChoice(storage, choice)`, `request(choice, call, fetch)`,
  `testServer(choice, fetch, permission)`.
- [x] **2. WebAssembly:** `toy_start(..., providers, ownModel, seed)`, the proxied
  HTTP call, and warm-up on the first `toy_llm_check()`.
- [x] **3. Page:** the sheet, start-up choice, help text, version, READMEs and journal.
- [x] **4. Verify:** `npm test`, `tsc`, wasm build, and the page in a browser against a
  stand-in server: test, save, a full turn, a server failure, and a saved comment.
