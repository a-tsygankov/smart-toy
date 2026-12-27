# Hosted simulator (ADR 0004)

The toy core and the local brain built to WebAssembly, served by a Cloudflare Worker so reviewers can talk to the toy from a link, mark its lines and keep their own toy memory online. Decision: [ADR 0004](../docs/adr/0004-hosted-simulator.md), option A. Models, keys and the way of a request: [simulators and models](../docs/simulators-and-models.md).

```
web/
  src/worker.ts        the Worker: sign-in, per-reviewer storage in D1, LLM proxy, marks
  public/              the page (index.html, app.js) + toy-web.js/.wasm (built)
    sim-ui/            the interface shared with the desktop simulator: a copy, see below
    toy-ui.js, .css    the toy's words, mark reasons and indicators for both simulators
  migrations/          D1 schema
  build-wasm.sh        emcmake toy/ -> public/toy-web.{js,wasm}
  wrangler.jsonc       Worker config (D1 smart-toy-sim, Workers AI binding)
```

## The interface (UI 0.9.0)

Both simulators show the same page ([ADR 0010](../docs/adr/0010-one-interface-for-both-simulators.md)). The controls come from [`sim-ui/`](../sim-ui/README.md) in this repository. To change one, edit it there, run `web/sync-sim-ui.sh` and commit the copy in `public/sim-ui/` too.

- The talk button, Stop, Mute, Mark and the six indicators never scroll away; only the conversation does.
- **Hold or tap to talk.** After the release the page listens until no new words came for 0.8 s (1.2 s on an iPhone), at most 2.5 s (4 s). When a browser ends a recognition early, as iPhones do, another starts and the parts are joined.
- **Mark** works on any line or on none, and adds a picture of the window (`screenshot_window`, migration 0003).
- **A mark is a draft until it is saved or discarded.** Minimise, Escape, other sheets and reloads keep its words, reason, line and picture (in this browser's storage); a bar above the conversation leads back. Pressing another line's flag offers to move the draft there. After a restart of the toy only the line's words go with it.
- **Conversations** plays written conversations with chosen models and compares the runs ([ADR 0014](../docs/adr/0014-written-conversations-to-compare-models.md)). They are in `public/scenarios.json`; the runs are in D1 (`runs`, migration 0004) for every reviewer, together with the runs of the desktop simulator (user `toy-sim-local`). Each question to a model counts towards the reviewer's calls per day.
- **Stories** ([how to write one](../docs/protocols/story-v1.md)): **Fast-forward** plays one story with the ticked models, **Open a story file** adds your own, and **Save as a file** under Read gives any story to start from. Your own stay in this browser.
- **The toy's memory as a file:** Memory and marks → Save to a file, Load from a file. It can also be saved and loaded in the parent app (`public/parent/toy-file.js`, [ADR 0019](../docs/adr/0019-the-toy-as-a-file.md)).
- **Performance** reports how busy the page was (an estimate: browsers do not give the processor load), memory, answer times and every query to a language model, for all reviewers together and without words or names. The rows are in D1 (`perf`, migration 0005), kept 90 days ([format](../docs/protocols/perf-log-v1.md)).
- A new deployment shows "Update"; `UI_VERSION` in `app.js` must equal `public/version.json`.

## How it works

- **The toy runs in the browser.** `toy/backends/web/src/web_main.cpp` puts the same `toy_core`, `toy_brain` and `toy_bridge` as the desktop simulator behind a small C API; the page draws the frame, plays the sound and feeds the child's words. The brain's LLM calls run on `std::async` threads (WebAssembly pthreads), so the Worker sends the cross-origin isolation headers.
- **Each reviewer has their own toy.** The brain's storage blobs (`brain.profile` with memories, `brain.voice`, `brain.feedback` with marks) are saved in D1 under the reviewer's identity and loaded before the toy starts, so the same name on another device meets the same toy. Audio is never stored.
- **Keys stay on the server.** The brain's `HttpClient` calls `/api/llm?url=<provider URL>`; the Worker checks the host, adds the key and caps calls per reviewer per day (`LLM_CALLS_PER_DAY`). Workers AI is answered from the `AI` binding (no key); Groq, Gemini and OpenRouter are used when their keys are set as Worker secrets.
- **The toy as a file (UI 0.15.0).** Memory and marks → "Save to a file" and "Load from a file…" move a toy between this page and the desktop simulator, with every date ([ADR 0019](../docs/adr/0019-the-toy-as-a-file.md)). The toy that was here is kept for seven days.
- **Your own model server (UI 0.9.0).** Settings → Language model → "Change the model", or the LLM light → "Change model", switches this browser to an OpenAI-compatible server on your network (Ollama, LM Studio, llama.cpp, vLLM). The page calls it directly (`public/own-llm.js`); the Worker is not involved and the daily cap does not apply. The address and key stay in the browser's `localStorage`; the WebAssembly knows only the stand-in name `http://my-server`, so comments carry the model and its answers but not the address. If the server fails, the toy uses its script, never the online models. Needs Chrome 142+ or Edge for an `http://` address (allow "local network" when asked), and the server must listen on the network and allow the page's origin, for example `OLLAMA_HOST=0.0.0.0 OLLAMA_ORIGINS=https://smart-toy-sim.<account subdomain>.workers.dev ollama serve`. Design: [spec](../docs/superpowers/specs/2026-12-22-own-llm-server-design.md).
- **Speech.** Hold to talk uses the browser's speech recognition (Chrome and Edge send audio to Google, Safari to Apple; Firefox has none), or type. The toy's lines are spoken by the browser's voice (pitch raised a little); *Browser voice* in the settings picks which one, for each language, and keeps the choice in this browser (`browser-voices.js`). Without a choice, premium and enhanced system voices come first, then Google and "natural" ones; the mouth follows a babble track of the same line, which can also be heard instead ("Toy babble").
- **The toy's own Russian voice (UI 0.23.0).** *Voice → Toy voice (Russian)* speaks with tiny-voca-ru (int8, voices F1–F5) inside the page, on ONNX Runtime Web: WebAssembly on the processor, one thread, in a Web Worker (`public/tts-ru/worker.js`), apart from the toy's own WebAssembly. It loads about 14 MB, only when chosen. The page hands the samples to the toy (`toy_hand_voice`, `toy_voice_ready`, `brain/handed_voice.hpp`), so the mouth moves with the real voice. At the start the toy waits for it up to 4 s, so that its first words are in the same voice. While it loads, if it fails or does not answer in 6 s, and for English, the browser's voice speaks. The text front end is a JavaScript port of the Python one: `tools/export-tts-ru.py` writes its tables and the answers `test/tts-ru.test.mjs` compares it with. `voice-files.mjs` (after `npm ci`) copies the models from `toy/voices` (Git LFS) and the runtime from `node_modules` into `public/tts-ru/model/`. The weights are Open RAIL-M with use restrictions: the licences are served beside them.
- **Language.** The toy starts in Russian (`?lang=en` for English on a new toy). The RU/EN buttons, or saying "speak English" / "по-русски", switch it; the choice is saved in that reviewer's profile.
- **Marks.** The flag next to any of the toy's last 64 lines saves an ADR 0003 mark in the reviewer's `brain.feedback` (`toy_mark_line(id, …)`: the WebAssembly keeps those lines with their source, band and the child who heard them, so the scope follows the reason as in ADR 0003); the panel lists every reviewer's marks.
- **LLM indicator.** It names the first model that answers: green (ready), amber (some providers rest), red (script only). Press it for each provider's state, the last turn and "Check now". The check reads only model lists, so it costs no LLM calls.
- **Comments with context.** Every mark and every comment, about a line or about none, is also saved in the D1 `comments` table (`POST /api/comments`) with the context to analyse it: the toy's status (step, band, profile, mode, language, the last line's source), voice and browser, the deployed commit (`BUILD_SHA`, set by the deploy), the toy's face as JPEG when it said the line and when the comment was written, the simulator's settings, the child's profile, the last 24 turns with the time each part took and the health of each part (`toy_details()`, `toy_llm_health()` and the page's own record of hearing, voice and storage), the conversation and diagnostic lines around that line (including `console.warn`/`error` and page errors), and the latest LLM calls with request, response, model, times, sizes and tokens (`toy_llm_trace()` in the WebAssembly; keys never reach the page). Things the child said that worried the toy are counted, not sent. Notes and better lines hold 500 characters; the boxes grow with the text, count it, and too long a text is not sent. `kind` is `mark`, `comment` or `general`; `state.about` names the line (`line` id, `lineAt`, `band`, `linesAgo`, `latest`) or says `"general"`. A daily scheduled session analyses new comments and opens a report pull request: see [docs/feedback-reports](../docs/feedback-reports/README.md).
- **Export.** `GET /api/comments/export?after=<id>&limit=50&screenshots=0` with `Authorization: Bearer <FEEDBACK_EXPORT_TOKEN>` returns new comments oldest first (`{ after, last, more, comments }`). Set the optional `FEEDBACK_EXPORT_TOKEN` repository secret to turn it on; the daily analysis reads D1 through the Cloudflare connector and does not need it.
- **Report.** `/report/` lists what the written conversations found: open, fixed, or not a problem, with the newest results of each line. Mark, open again or add a problem there; "Failing often" suggests lines from the recorded runs. A pull request that fixes one marks it in its own migration (the pattern is at the top of `migrations/0006_findings.sql`), so the mark appears with the deploy.
- **Parent app (ADR 0008).** `/parent/` is an installable page for grown-ups on the same sign-in: the child's name, toy's nickname, birthday, age, band and language; topics the toy must not bring up; what the toy remembers (concerns first, Forget); how the sums went and which come back (ADR 0018: remove, delete all, switch off), and whether the toy may say answers in homework (ADR 0021); marks (switch off, delete); and the grown-up's own history. It edits the same `brain.*` blobs (`GET /api/parent/state`, `GET /api/parent/history`, and `PUT /api/storage/<key>` with `x-base-updated`, answered 409 with the newest text when the toy saved meanwhile; the page then re-applies its edits). An open toy page in the same browser shows "reload" and stops writing the changed blobs. Formats and merging live in `public/parent/model.js` and `ops.js`, tested by `test/parent.test.mjs`.
- **Sign-in.** A name and the shared passcode (`SIM_PASSCODE` secret) give a signed 30-day cookie; the name is the key of that reviewer's memory. With Cloudflare Access in front of the Worker, set `ACCESS_TEAM_DOMAIN` and `ACCESS_AUD` and the Access email is used instead.

## Build and run locally

`smart-toy web start` does all of this ([commands](../docs/commands.md)); by hand:

```bash
source ~/emsdk/emsdk_env.sh          # Emscripten 7.0.5
web/build-wasm.sh
cd web && npm ci
echo 'SIM_PASSCODE=dev' > .dev.vars
npx wrangler d1 migrations apply smart-toy-sim --local
grep -v '"ai": {' wrangler.jsonc > wrangler.local.jsonc   # Workers AI needs a remote session
npx wrangler dev -c wrangler.local.jsonc
```

## Deploy

`.github/workflows/web.yml` builds on every pull request and deploys on every push to `main` that touches `toy/` or `web/`. It needs the repository secrets `CLOUDFLARE_API_TOKEN` (Workers Scripts: Edit and D1: Edit on the account), `CLOUDFLARE_ACCOUNT_ID` and `SIM_PASSCODE`, and optionally `GROQ_API_KEY`, `GEMINI_API_KEY`, `OPENROUTER_API_KEY`. The URL is printed in the run summary: `https://smart-toy-sim.<account subdomain>.workers.dev`.

To set all of this up from a Windows PC in one go, run:

```powershell
powershell -ExecutionPolicy Bypass -File web\setup-cloudflare.ps1
```

It signs in to GitHub (`gh auth login`) and Cloudflare (`wrangler login`, in the browser), picks the account (the one in `setup-secrets.local.ps1`, the only one, or asks), opens Cloudflare's token page pre-filled with Workers Scripts Edit, D1 Edit and Account Settings Read (Cloudflare lets no script create tokens, so you press Create and paste the token; it is checked against the account's Workers and the `smart-toy-sim` database), makes a reviewer passcode, saves `CLOUDFLARE_API_TOKEN`, `CLOUDFLARE_ACCOUNT_ID`, `SIM_PASSCODE` and any `GROQ_API_KEY`, `GEMINI_API_KEY`, `OPENROUTER_API_KEY` from the secrets file as repository secrets (`gh secret set`, values piped, never printed), starts the `web` workflow, follows it and prints the link and passcode. The deploy token and passcode are saved in `setup-secrets.local.ps1` (`CLOUDFLARE_DEPLOY_TOKEN`, `SIM_PASSCODE`), so a second run asks nothing. `-NoDeploy` sets secrets only, `-NewToken` and `-NewPasscode` replace the saved ones. Needs Node.js and the GitHub CLI (`winget install GitHub.cli`).

## Character picker (UI 0.1.0)
Original plush remains the default. Choose Foxy, Pip, Ollie or Bubbles below the display; the last selection is saved in this browser, independently of the toy profile and voice. Browser-only Canvas art responds to listening, thinking and speech; mouth motion is approximate, not the native PCM-driven viseme renderer. Reduced motion disables idle bobbing and periodic blink. The selected face is included in existing feedback snapshots. Native simulator, firmware, worker API and D1 schema are unchanged.

**Since UI 0.18.0** Pip is a whole robot (`public/pip.js`) with a face for each mood, movements and a preview, like Bubo (`public/bubo-fur.js`). Both read the toy's state through `ToyCharacters.moment` in `public/characters.js`. Foxy, Ollie and Bubbles are switched off.

## Shared 3D companions (UI 0.2.0)
Trumbo, Piko and Momo are procedural meshes rendered by the same C++17 code in SDL2 and WebAssembly. New installations default to Trumbo with plush material; existing character choices remain. Six stylized material approximations, balanced/detailed geometry, manual/auto rotation, live state and preview modes. Browser preferences are local, native preferences are saved to `.toy-sim-companion`. Native keys: F8 character, F9 material, F10 quality, F11 auto rotation, comma/period rotate, F7 mood, G original display. 30 FPS target; depth-sorted flat-shaded triangles, no GLB or realistic fur yet. Browser rendering pauses in hidden tabs. Native screenshots still capture the core display rather than the new companion. No firmware or database changes. Actual laptop performance and visual fidelity must be tested.

## Trumbo refinement (UI 0.2.1)
Trumbo has a broader head, seated body, paws, tail, raised collar decoration and trumpet-shaped trunk. Shared C++ software rasterizer uses interpolated normals/colors and depth buffer rather than triangle painting; fixes reversed outer trunk winding and limits the dark bore to a recessed tip. Piko/Momo geometry otherwise unchanged. 360/480-pixel output. Materials remain stylized procedural approximations; no photorealistic fur or measured laptop FPS. Regression covers draw-order independence and occlusion. 

## Trumbo material and expression pass (UI 0.2.2)
Seven materials: plush fabric, long fur (old fluffy selection), smooth skin, ceramic, velvet, wood, short fur. New preferences default to short fur; saved indexes remain compatible. Fur uses bounded depth-tested screen-space fibers and directional surface grain, not groomed 3D strands. Trumbo's emotion identity and intensity are taken from core state; preview adds excited, surprised, sad, curious and caring. Listening uses camera-directed gaze, ear movement and nearly still trunk; thinking looks up with asymmetric eyebrows and head tilt; happiness uses smiling eyes, tail wag and occasional hops; sleepy and sad lower head and ears. Native F9 cycles seven materials; F7 previews moods. Tests compare actual raster output and animation. Actual iPhone/laptop FPS and subjective visual differences still need verification.

## Trumbo groom and body movement (UI 0.2.3)
Five materials remain: plush fabric, short fur, long fur, smooth skin and velvet. Ceramic/wood preferences migrate to short fur. Trumbo fur now uses deterministic surface-attached curved guides and depth-tested tapered antialiased fibers; bounded geometry and no physics. Movement preview selects Automatic, Stand, Wave one paw, Gesture both paws, Jump; native F12 cycles these modes. Rear feet are anchored during rise/crouch and upper limbs use connected shoulder/elbow/wrist geometry. Jump uses anticipation, push-off, parabolic flight, compression and recovery. Sleepy lid cycle starts half open, slowly closes, holds, then reopens halfway. References: https://hhoppe.com/proj/fur/ and https://caveacademy.com/wiki/post-production-shots/animation/animation-training/introduction-to-animation-course/how-to-animate-a-jump/ . This is a custom CPU renderer, not a full GPU shell-and-fin implementation. Actual device FPS, gait quality, and subjective groom quality remain unverified.

## Trumbo jointed model (UI 0.2.6)
Trumbo is drawn from a jointed mesh made in Claude 3D Builds (`toy/assets/trumbo/`, baked by `toy/tools/bake-trumbo.py`) instead of ellipsoids. Moods and modes are blended joint motions, so one fades into the next. His ears gesture in every mood and while he speaks (`docs/research/elephant-ears.md`). While listening they open with the child's loudness, and he moves on the beat of a song (preview Singing shows it). Click the toy to tap it; click an ear and that ear answers. Movement preview adds Trumpet, Dance, Wave an ear and Peekaboo; native F12 cycles all nine. Actual phone FPS remains unverified.

## Trumbo's layered fur (UI 0.2.9)
Long fur is the default, with the numbers and colours of the fur lab's "Long" coat. With WebGL2, Trumbo's plush, long, short and velvet coats are drawn by the graphics chip: the skin once, then 10 to 44 thin layers of hair (`public/fur.js`, `public/trumbo-fur.js`). The toy still moves him: `toy/backends/shared/trumbo_rig.hpp` hands over his mesh once and a matrix per bone each frame, and says how the coat shows his mood. Dragging over the fur strokes it and he answers softly; dragging beside him turns him. A slow device first loses layers, then pixels; without WebGL2, or below about 10 pictures a second, the C++ rasterizer draws him as before. **Drawing** picks one by hand, and the line under the controls shows the speed. Reviewers' comments carry the speed too. Smooth skin, Piko and Momo stay on the processor.
