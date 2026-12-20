# P05 · Parent phone app

> **First version built on the hosted simulator** (December 20, 2026): [ADR 0008](../../../adr/0008-parent-app.md) lists what exists (child profile with birthday, topics to avoid, memories, marks, history) and what from this plan is still to do.

**Own** apps/parent/{src,public,tests}, tests/e2e/parent/. TypeScript/Vite/Lit, responsive PWA on same HTTPS origin as the local API. Build against P01 mocks. The house serves the compiled app. Use authenticated, HTTP-only secure session cookies with origin/CSRF checks for writes. Cache static assets; exclude private API responses, care data, images and transcripts from the service worker.

### 1. Supervise active play

- [ ] Pair via physical one-time code, select child or guest, and show toy, capture/shutter, current game, connectivity and stop state. Render requested, applied and expired from the event stream. Disable stale resume on reconnection.
- [ ] Handle phone lock, background, network switch and SSE reconnect by fetching authoritative state. Local physical controls always work if the phone disconnects.
- [ ] Add a remote mode using P07 with status/pause permissions. Label features requiring a LAN session in the UI. Run npm --prefix apps/parent test against fixture streams with delayed and reordered acknowledgements.

### 2. Edit the family memory book and character

- [ ] Enable review of uncertain names, exact jokes, provenance, former favorites, nickname use, routines, activities, places, age and birthday. Support edit, explicit pin, forget and retention controls. Display revision conflicts and offer reload with the unsaved edit visible.
- [ ] Separate care notes, parent-approved play rules and ordinary memories. Add guardian reauthentication for sensitive views, accessible tap targets and RU/EN strings. Include character/personality, language, accent, voice and speed previews. Replace unavailable voices with a clear fallback selection.
- [ ] Run npx playwright test tests/e2e/parent from the repo root, with Playwright installed by the root lockfile. Test mobile WebKit and Chromium, keyboard navigation, correction Бубус → Бубусь, repeat/deletion, denied guest access and absence of sensitive content from browser caches. Record any iPhone hardware-only checks.
