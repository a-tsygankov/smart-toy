# ADR 0004 · Running the simulator from Cloudflare so more people can try it, mark it and tune it

- **Status:** Accepted (December 14, 2026). The owner chose option A. First version built: see [web/README](../../web/README.md).
- **Deciders:** project owner
- **Related:** [ADR 0001 HAL](0001-hardware-abstraction-layer.md) (brain behind P01), [ADR 0002 simulator](0002-toy-simulator.md) (option D "browser build" was left open), [ADR 0003 age and marks](0003-age-adaptation-and-feedback.md) (the mark pipeline a shared sim would feed), [P07 cloud](../superpowers/plans/packages/07-cloud.md), [P09 simulator plan](../superpowers/plans/packages/09-simulator.md), [architecture handoff §10](../handoffs/architecture.md)

## Context

The owner wants the simulator reachable from Cloudflare hosting, so that more people (family, friends, testers) can talk to the toy, comment on what it says and adjust how it behaves, without building `toy-sim` on a Windows PC.

What exists today (main at `23676ad`):

| Part | Today | What it means for hosting |
|---|---|---|
| Toy core (`toy/core`, ~870 lines) | Portable C++17 over HAL interfaces, no platform headers | Compiles to WebAssembly as is; needs a `web` backend for the HAL |
| Window (`toy/backends/sim`) | SDL2: framebuffer, keyboard/mouse, audio | Emscripten ships an SDL2 port (canvas + WebAudio), so most of it carries over |
| Brain (`toy/brain`, ~2,900 lines) | Pure C++17: introduction, companion games, profile, memories, safety checks, LLM chain over an injected `HttpClient` | Compiles to WASM too. `HttpClient::request` is synchronous and runs on a `std::async` thread, so in the browser it needs pthreads (cross-origin isolation headers) or Asyncify |
| LLM keys | `setup-secrets.local.ps1` on the owner's PC; providers Groq → Workers AI → OpenRouter → Gemini | Keys must never reach a browser. Something server-side has to hold them |
| Speech in | sherpa-onnx + Parakeet TDT 0.6B v3, ~520 MB download, CPU | Far too big for a web page. Needs a browser or server alternative |
| Speech out | Piper / Supertonic (~420 MB), Windows SAPI, espeak-ng, babble | Same: too big to ship whole; per-voice files are 25–90 MB |
| Marks (ADR 0003) | Designed, not built: `brain.feedback` notes, simulator key X | A hosted sim needs them in a shared store, not per PC |

Constraints that shape every option:

- **Who uses it.** Grown-up reviewers, not children. The product keeps child data on the house ([P07](../superpowers/plans/packages/07-cloud.md): "cloud-enabled speech/inference is a separate future opt-in with its own data and provider review"). The hosted sim is a review tool and must not become the place where real children's voices or profiles live.
- **Cost.** The owner works on free tiers. Cloudflare's free Workers plan gives 100,000 requests a day and 10 ms of CPU per request; static assets are free and unlimited but each file is capped at 25 MiB ([limits](https://developers.cloudflare.com/workers/platform/limits/)). D1 and SQLite Durable Objects are on the free plan (5 GB total; 5 M rows read and 100 k written a day). Workers AI gives 10,000 neurons a day free ([pricing](https://developers.cloudflare.com/workers-ai/platform/pricing/)). Cloudflare Access (Zero Trust free plan) covers small teams at no cost; it now signs people in with a Cloudflare account by default and can add one-time PIN by email.
- **Token.** The owner's Cloudflare API token currently lacks the Workers AI permission. A Worker that calls Workers AI through its `AI` binding does not need that permission at run time, but deploying needs Workers Scripts, D1 and (for Access) Access Apps edit rights.
- **Language.** The owner works mainly in TypeScript and Java; anything server-side on Cloudflare should be TypeScript.

## What "adjust the toy's behaviour" can mean

A reviewer cannot recompile C++, so tuning only works on things that are **data**. Most of the brain's behaviour can be made data without changing the code paths:

| Tunable | Where it lives now | As data |
|---|---|---|
| System prompt sections, per-band "talk like this" block (ADR 0003 L1) | `llm.cpp` string | Text in a behaviour pack |
| Age-band table: sentence and word caps, number ranges, clue counts | Planned in ADR 0003 | JSON rows |
| Jokes, riddles, animal puzzles with `minAge`/`maxAge` | `companion.cpp` arrays | JSON lists per language |
| Blocked words, young-band word list | `safety.cpp` | JSON lists (can only be added to by reviewers, never removed) |
| Voice and pitch | `brain.voice` | Already a setting |
| Grown-up marks | `brain.feedback` (ADR 0003) | Rows in a shared table |

A **behaviour pack** = one versioned JSON file holding these. The brain reads it at start (falling back to the compiled-in defaults), the hosted sim edits drafts of it, and the native `toy-sim` can load the same file (`--behaviour pack.json`). Every LLM line logs the pack version, so a mark points at the pack that produced it. Reviewers propose changes; only the owner publishes a new version. This part is the same in every option below.

## Options

### A. The whole toy in the browser, a thin Worker for keys and marks

Build `toy-sim` with Emscripten: core + brain + a `web` HAL backend (SDL2 port to a canvas, WebAudio for speaker and mic, IndexedDB for `Storage`). Serve it as static assets from a Worker. The same Worker, in TypeScript, adds three small routes:

- `POST /api/llm` — the brain's `HttpClient` points here instead of at Groq/Gemini; the Worker adds the key (Worker secret), forwards to the provider and streams back. Provider fallback stays in the C++ chain. Optionally the Worker also offers Workers AI through its binding as one more provider.
- `/api/marks` — ADR 0003 marks go to **D1** (turn id, line, source, pack version, reason, note, better line, reviewer email from Access).
- `/api/packs` — read the published behaviour pack, save drafts, owner publishes.

Next to the toy canvas, a TypeScript review panel: the transcript with a mark button on every toy line, a list of everyone's marks, and the behaviour-pack editor. Cloudflare Access in front of everything.

Speech in the browser: **typed input always**; the browser's Web Speech API (`SpeechRecognition`) where it exists (Chrome and Edge send audio to Google, Safari to Apple; Firefox has none); optionally **Whisper on Workers AI** through the Worker (46.6 neurons per audio minute, so a 5-second turn is about 4 neurons and the free tier covers roughly 2,000 turns a day). Speech out: the browser's `speechSynthesis` (Russian voices exist on Windows, macOS, Android, quality varies), with the existing pitch shift applied to WebAudio; optionally one sherpa-onnx WASM Piper voice (~60 MB) from R2 or Hugging Face for a consistent toy voice. Workers AI has no Russian text-to-speech of its own (MeloTTS has no Russian and is being retired; Aura is English and Spanish).

- **+** One codebase: the same C++ core and brain as the native sim and the boards. No port, nothing to keep in step except the `web` backend.
- **+** Cheapest: static files are free; one Worker request per LLM turn; fits the free plan with a wide margin. The real cap is the LLM providers' own free quotas, shared by every reviewer.
- **+** Mouth sync and reflexes run locally, so the toy feels the same as on the PC.
- **+** Works without any P01 protocol code, which does not exist yet.
- **−** Recognition is weaker than Parakeet and depends on the browser; voices differ per reviewer's OS unless the WASM voice is used.
- **−** Each reviewer's toy state (profile, memories) lives in their browser. Reviewers cannot watch each other's sessions live; they share marks and packs, not sessions.
- **−** Emscripten toolchain in CI; pthreads need COOP/COEP headers (set in the Worker's `_headers` file).
- **−** The prompt and safety lists ship to the browser. Not secret, but visible.

### B. The toy in the browser, the brain on Cloudflare behind P01

The browser runs only the toy core (WASM, as in A). The brain runs per session in a **Durable Object**, speaking the P01 WebSocket protocol ADR 0001 planned for the house. Two ways to get the brain there: compile the same C++ brain to WASM inside the Durable Object (fits the 64 MiB Worker size), or port it to TypeScript as the reference for P03's house brain.

- **+** It is the ADR 0001 architecture for real: the toy talks P01 to a brain somewhere else. Building it here builds the P01 client and server the house needs anyway.
- **+** Every session is on the server: reviewers can watch a session live, the owner can replay any session, logs and marks sit next to each other, and a new behaviour pack applies to every session at once.
- **+** Keys never leave the server, and the prompt does not ship to browsers.
- **−** Needs P01 first (contract, client, server), which is not written. Several weeks before anyone can try anything.
- **−** Audio goes up for server STT (Workers AI Whisper) or the browser sends text from Web Speech; voice still has to come from the browser (no Russian TTS on Workers AI) or a paid third-party voice through AI Gateway.
- **−** More moving parts on the free plan; heavy sessions may push Durable Object CPU and the Workers Paid plan ($5 a month) becomes likely.

### C. Run the native `toy-sim` in a Cloudflare Container and stream it

Put the Linux `toy-sim` in a Cloudflare Container and stream window and audio to the browser (WebRTC or VNC).

- **+** No port at all; full Parakeet and Piper quality.
- **−** Containers need the Workers Paid plan and bill per running instance; the 1 GB of speech models goes into the image; one container per reviewer.
- **−** Microphone up and audio down through WebRTC is a project of its own, and latency makes the mouth and squeeze feel wrong.
- **−** Nothing from it carries over to the product.

### D. No hosted toy: a review site for sessions recorded on PCs

Testers run the native `toy-sim` (a Windows zip built in CI). Each session's transcript uploads to a Worker; a web page on Cloudflare lists sessions, lets people mark lines and edit behaviour packs.

- **+** Simplest server; full-quality speech.
- **−** Only people willing to install a Windows program can try the toy, and nobody on a phone. It is not "runnable from Cloudflare", which is what was asked.

## Comparison

| | A. Toy in browser | B. Brain on CF (P01) | C. Container stream | D. Review site only |
|---|---|---|---|---|
| Try it from a link, phone included | Yes | Yes | Yes, laggy | No |
| Same C++ as native sim and boards | Core + brain | Core (+ brain if WASM) | All | All |
| Keys stay server-side | Yes (Worker proxy) | Yes | Yes | n/a |
| Russian speech in | Web Speech / Whisper on Workers AI / typed | Whisper on Workers AI / Web Speech | Parakeet | Parakeet |
| Russian voice | Browser voices or one WASM Piper voice | Browser voices | Piper / Supertonic | Piper / Supertonic |
| Shared marks (ADR 0003) | D1 | Durable Object / D1 | Needs extra work | D1 |
| Live watch / replay of others' sessions | No (transcripts only) | Yes | Yes | Replay only |
| Behaviour packs tunable from the web | Yes | Yes, applies at once | Needs extra work | Yes |
| Needs P01 first | No | Yes | No | No |
| Cloudflare cost | Free plan | Free, likely $5/mo later | $5/mo + per-instance | Free plan |
| Effort to first link | About 1–2 weeks | Several weeks | 1–2 weeks, then audio pain | About 1 week |
| Carries over to the product | Web backend, Worker, packs, marks | P01, brain service | Nothing | Packs, marks |

## Privacy and safety

- **Grown-ups only.** The hosted sim is behind Access, for reviewers the owner invites. The welcome screen says so, and says not to bring a child to it. Real children talk to the house (P07 keeps their data there).
- **No audio stored.** Audio sent to Whisper is processed and dropped (Workers AI lists Whisper as zero data retention). Transcripts are kept only for lines someone marks, with the reviewer's Access email and the pack version.
- **Browser speech services.** Web Speech in Chrome/Edge sends audio to Google, Safari to Apple. The panel says which recogniser is on; Whisper or typed input avoids it.
- **LLM provider terms.** Free tiers differ: Gemini's unpaid API terms let Google use prompts to improve its products and forbid services aimed at under-18s, which is fine for adult reviewers and another reason the product brain will need a separate provider review. Reviewers should not type real children's names or details; the existing personal-details check already strips them from replies.
- **Abuse and cost.** Access stops strangers; the Worker also caps LLM calls per reviewer per day so one person cannot use up the shared free quota.
- **Notes can only tighten.** As in ADR 0003, behaviour packs edited by reviewers can add blocked words and stricter rules but cannot remove the safety lists; the owner publishes.

## Recommendation

**A now, shaped so it becomes B later.**

1. **Behaviour packs first** (needed by every option): move prompt sections, the ADR 0003 band table, jokes and riddles and the extra word lists into a versioned JSON pack the brain loads; native `toy-sim --behaviour` reads it.
2. **Web backend**: Emscripten build of core + brain (`toy/backends/web`), SDL2 port, WebAudio, IndexedDB storage, typed input and Web Speech; `HttpClient` → `fetch` to the Worker.
3. **Worker** (`cloud/sim`, TypeScript, Wrangler): static assets, `/api/llm` proxy with keys as secrets and a per-reviewer cap, `/api/marks` and `/api/packs` on D1. Access in front with Cloudflare sign-in plus one-time PIN for invited emails.
4. **Review panel** (TypeScript): transcript with ADR 0003 mark reasons, everyone's marks, pack drafts and diff; publish is owner-only.
5. **Optional**: Whisper on Workers AI for speech in, one WASM Piper voice from R2 for a consistent voice.
6. **Later, when P01 is written**: move the brain into a Durable Object (option B). The web toy, the Worker, D1 marks and packs stay; only the brain moves.

This costs nothing on the free plan, needs no Workers AI permission unless step 5 is wanted, and every piece except the in-browser brain carries over to the product.

## Questions for the owner

1. **Which option:** *decided December 14, 2026:* A, the toy and brain in the browser with a thin Worker.
2. **Who gets in:** only people you invite by email (recommended), or anyone with a Cloudflare account, or an open link with a shared code?
3. **Speech in:** typed + browser Web Speech only (free, no new permission), or also Whisper on Workers AI (needs the binding; the token used for deploys must be allowed to bind Workers AI)?
4. **Domain:** a `*.workers.dev` address, or a domain you already have on Cloudflare?

## Decision

Adopt **option A**: core + brain compiled to WebAssembly and served from a Worker, with a TypeScript Worker for the LLM key proxy, D1 marks and behaviour packs, behind Cloudflare Access. Build in the order of the recommendation; move the brain to a Durable Object behind P01 (option B) once P01 exists.

**First version (December 14, 2026; the owner asked to deploy it and give each user their own memory online).** Built without the behaviour packs, which come next:

- `toy/backends/web` builds core + brain + bridge with Emscripten (pthreads for the LLM thread); `web/` holds the Worker and the page.
- Each reviewer's brain blobs (`brain.profile` with memories, `brain.voice`, `brain.feedback`) live in D1 `smart-toy-sim`, keyed by the reviewer's identity, and load before the toy starts.
- Sign-in: name + shared passcode (`SIM_PASSCODE`) for now, because setting up Cloudflare Access needs Zero Trust rights the deploy token does not have; Access identities are used automatically once `ACCESS_TEAM_DOMAIN` and `ACCESS_AUD` are set.
- LLM: Workers AI through the Worker's `AI` binding (no key, free 10,000 neurons a day), plus Groq, Gemini and OpenRouter when their keys are Worker secrets; 400 calls per reviewer per day.
- Speech: browser recognition or typing; the browser's voice speaks the lines while the mouth follows a babble track of the same line.
- `.github/workflows/web.yml` builds on pull requests and deploys on pushes to `main`.
