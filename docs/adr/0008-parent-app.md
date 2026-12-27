# ADR 0008 · Parent app, first version

- **Status:** Accepted (December 20, 2026). The owner asked for the parent app to be built without supervision ("continue implementing tasks which can be completed without supervision. Parent app, …"), so this record states the defaults that were chosen and built. Each can be changed later.
- **Deciders:** project owner (defaults picked by the building session)
- **Related:** [P05 parent app plan](../superpowers/plans/packages/05-parent.md), [ADR 0003 age bands and marks](0003-age-adaptation-and-feedback.md), [ADR 0004 hosted simulator](0004-hosted-simulator.md), [singing games](../research/singing-games.md) (birthday date), [games and topics](../research/games-and-topics.md), `web/public/parent/`, `web/src/worker.ts`, `toy/brain/include/toy/brain/profile.hpp`

## Context

P05 describes the full parent app: a Lit PWA served by the house over P01, with pairing, live supervision, a family memory book, care notes and voice previews. None of that infrastructure exists yet: there is no house (P03) and no P01 server. What exists is the hosted simulator (ADR 0004), where each signed-in reviewer has their own toy whose brain blobs (`brain.profile`, `brain.feedback`, `brain.voice`) live in D1.

Several open decisions are waiting on a parent app: the birthday date for the birthday song (singing games, decision 4), a grown-up's band pin and its marks (ADR 0003), and topics a family does not want the toy to bring up.

## Decision

Build the first version **on the hosted simulator**, as a second page of the same Worker, editing the same blobs the toy uses. Nothing here is specific to Cloudflare except the transport: the page reads and writes the brain's own text formats, so the same screens can later talk to the house over P01 `settings.*` and `feedback.*` messages.

### What it does (v1)

| Screen | What a grown-up can do | Stored in |
|---|---|---|
| Child | Name, toy's nickname, **birthday** (new), age, band pin (or "by age"), language; colour, animal and introduction state shown read-only | `brain.profile` |
| Topics to avoid | Add and remove up to 20 topics (new) | `brain.profile`, `avoid=` lines |
| What the toy remembers | Concerns first, in their own box; then memories by topic; **Forget** any of them. Since [ADR 0017](0017-memory-that-finds-old-facts.md) also **Keep**, whether it is real, and the fields picked up in talk | `brain.profile`, `memory=` lines |
| What the toy remembers: the toy as a file | Save the toy to a file, load one, go back for seven days ([ADR 0019](0019-the-toy-as-a-file.md)) | `brain.profile`, `brain.talk`, `brain.feedback`, `brain.before_import` |
| Marks | Every ADR 0003 mark with reason, scope (child or family), band, note and better line; switch it off or delete it | `brain.feedback` |
| History | The grown-up's own marks and comments, newest first, without screenshots or logs | D1 `comments` |

### Defaults chosen

1. **One child per toy.** The brain's profile holds one child; marks already carry a child's name. Several children per toy needs a brain change (profiles by child, a "who is talking" step) and is left for later.
2. **Birthday wins over the stated age** when it gives 1 to 14 years; otherwise the stored age (growing a year after it was said) is used as before. With a birthday the introduction skips "how old are you". `isBirthday()` is ready for the birthday song. The toy never asks a child for a date.
3. **Topics to avoid are family rules.** They go into the LLM prompt as a quoted list ("never bring up these topics; if the child raises one, say kindly it is a question for a grown-up and change the subject") and survive "start over", like marks. They are prompt-only for now: there is no word-level post-filter, because Russian word endings would make it both leaky and over-eager. They only make the toy stricter.
4. **Same sign-in as the toy** (name + passcode cookie, or Cloudflare Access). `/login?next=/parent/` returns to the parent app. Guardian re-authentication for sensitive views (P05) is deferred until there are real families.
5. **Edits as operations, merged on conflict.** The page keeps a list of edits over what the server last sent. Saves send `x-base-updated`; if the toy saved meanwhile, the Worker answers 409 with the newest text, the page re-applies the same edits to it and saves again, so a memory the toy learned a second ago is never lost and the grown-up's edits win. Unknown profile keys are kept as they are.
6. **An open toy page in the same browser is told** (BroadcastChannel `smart-toy`): it shows "A grown-up changed the toy's settings, reload" and stops writing the changed blobs until reloaded, so its older copy cannot overwrite the edits. A toy page open on another device can still overwrite them on its next save; P01 fixes this properly by making the brain the only writer.
7. **Installable PWA**, scope `/parent/`. The service worker caches only the page's own static files as an offline fallback, network first; API answers (profile, memories, marks, history) are never cached. Update checks run on start, on return to the foreground and on reconnect; a new version is offered with a Reload button, which warns first when there are unsaved edits.
8. **English only** for v1, like the rest of the hosted simulator. RU strings come with the house version.
9. **No transcripts.** The toy keeps no recordings or full conversations; "history" is the grown-up's own marks and comments.
10. **Made-up data only on the hosted simulator**, as the sign-in page already asks.

### API added to the Worker

- `GET /api/parent/state`: `{ user, build, blobs: { key: { text, updated } } }` for the signed-in user.
- `GET /api/parent/history?limit=100`: own rows from `comments` (id, time, kind, category, text, better, line, source).
- `PUT|DELETE /api/storage/<key>` accept an optional `x-base-updated` header; a mismatch returns 409 `{ updated, text }`. Since UI 0.20.0 the toy page sends it too (`GET /api/storage?versions=1` gives the versions): a page left open elsewhere stops saving and asks to be reloaded, where before it wrote its old toy over the new one. PUT now returns `{ ok, updated }`.

No D1 migration is needed.

Added December 24, 2026:

- `POST /api/parent/forget` with `{ texts, after }` takes forgotten facts out of the signed-in user's marks and comments, five rows a call; the answer `{ cleared, after, more }` says where to go on. The parent app calls it after it has saved the profile, and Save tries again if it failed.
- It clears the fact's own words, and any line of talk that holds all its telling words, from the line, the state, the log and the requests to a model. If the talk itself was about it, the pictures go too. What the grown-up typed stays.
- Only rows stored since migration `0010_comments_forget.sql` (`forgettable = 1`). Older rows stay as they were, because clearing can't be undone.
- The child's favourite colour and animal can be set here. Like the toy's nickname, they are then locked against the child's talk; an empty field unlocks.

## Consequences

- The brain profile format gains two keys, `birthday=` and `avoid=`; older brains ignore them (and would drop them on their next save, which only matters for a mixed deploy).
- The P01 contract still needs `settings.set` (band, birthday, voice, avoid topics), `profile.get`, `memory.forget` and `feedback.list` / `feedback.set` for the house version; the screens and `web/public/parent/model.js` map onto them one to one.
- Not built yet from P05: pairing, live supervision and stop, guest mode, care notes and parent-approved play rules, pinning memories, retention controls, voice previews, RU strings, Playwright WebKit runs.

## Outcome

Built in the same pull request: `toy/brain` (profile keys, `currentAge` from the birthday, `isBirthday`, the avoid-topics prompt section, "start over" keeps the topics), `web/src/worker.ts`, `web/public/parent/` (page, `model.js`, `ops.js`, service worker, manifest), the toy page's banner, and tests (`toy/tests/brain_tests.cpp`, `llm_tests.cpp`, `web/test/parent.test.mjs`).
