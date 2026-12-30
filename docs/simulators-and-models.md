# How the simulators, their controls and the models work together

As of December 23, 2026 (`main` at `fe7f375`, UI 0.7.0). It describes what is built, not what is planned. Every setting and file below is named, never its value.

## In short

| | Local simulator | Online simulator |
|---|---|---|
| Start | `toy-sim` (`toy/tools/run-sim.ps1`, `run-sim.sh`) | The [hosted page](../web/README.md), on a phone or a desktop |
| The toy (core and brain) runs in | `toy-sim`, a native program on the PC | The browser tab, as WebAssembly |
| Language model requests go | From the PC **straight to the provider**, or to a model server on the same PC | From the browser to **our Cloudflare Worker**, which passes them on |
| API keys are in | Environment variables, `cloud-secrets.local.env` or `setup-secrets.local.ps1` on the PC | Secrets of the Worker. The browser never has one |
| Speech recognition | Parakeet v3 on the PC, or the small TinyASR | The browser's own service (Google or Apple, by browser), or TinyASR in the page |
| Voice | Supertonic, Piper and others on the PC | The browser's own voice |
| Works without internet | Yes, with a local model or with the built-in rules | No |

**The online simulator on a phone and on a desktop is the same thing**: same page, Worker, keys and models. [Case 3](#case-3-the-online-simulator-on-a-desktop) lists the few differences.

**There is a third simulator, `toy-sim-rs`**: the same toy as WebAssembly in a native window, with no browser. Keys, models and recognition are as in the local simulator; the window and what it leaves out are [its own](../toy/backends/rust/README.md). The rest of this page is about the other two.

**The language model only helps the toy understand.** Rules in the brain keep the conversation, the games and the safety checks. With no model at all, the toy still talks, and it warns about sockets, fire, pills and windows by itself.

## What is shared

Both simulators are built from the same C++ and the same page. They differ only at the edges: how sound gets in and out, how a request leaves, and where things are saved.

```mermaid
flowchart TB
    subgraph page["Control page · the same in both"]
        UI["sim-ui: talk, type, Stop, Mute,<br/>Mark, settings, indicators"]
        WORDS["toy-ui.js: the toy's words and settings"]
    end
    subgraph toy["The toy · the same C++ in both"]
        CORE["ToyCore<br/>states, face, listening"]
        LINK["LocalBrainLink<br/>runs one turn"]
        BRAIN["IntroductionScenario<br/>rules, games, memory, safety"]
        CHAIN["LlmChain<br/>picks a provider, falls back"]
    end
    subgraph edges["Different in each simulator"]
        REC["Recognizer"]
        VOICE["Voice and Singer"]
        HTTP["HttpClient"]
        STORE["Storage"]
    end
    page -->|"local: WebSocket on 127.0.0.1<br/>online: calls into WebAssembly"| CORE
    CORE --> LINK
    LINK --> BRAIN
    LINK -->|"only when the rules need help"| CHAIN
    LINK --> REC
    LINK --> VOICE
    CHAIN --> HTTP
    BRAIN --> STORE
```

## Case 1: the local simulator

`toy-sim` does all the work. Its window is a web page that `toy-sim` serves to this computer only ([ADR 0010](adr/0010-one-interface-for-both-simulators.md)); the page shows the toy and sends button presses. It makes no model request and holds no key.

```mermaid
flowchart LR
    subgraph pc["Your PC"]
        PAGE["Control page<br/>Edge or Chrome window<br/>127.0.0.1:8770"]
        SIM["toy-sim<br/>core, brain, LlmChain"]
        STT["Speech recognition<br/>Parakeet v3"]
        TTS["Voices<br/>Supertonic, Piper, system"]
        SING["Singing<br/>CHiAKi DiffSinger"]
        LOCAL["Local language model<br/>llama-server :8080<br/>or Ollama :11434"]
        KEYS[/"Environment variables, then<br/>cloud-secrets.local.env, then<br/>setup-secrets.local.ps1"/]
        CKEYS[/"cloud-secrets.local.env"/]
        DISK[(".toy-sim<br/>memory, marks, runs, logs")]
    end
    subgraph net["Internet"]
        D1[("Cloudflare D1<br/>reviewers' marks")]
        PROV["Groq, Workers AI,<br/>OpenRouter, Gemini"]
    end
    PAGE <-->|"presses, lines, picture"| SIM
    SIM --> STT
    SIM --> TTS
    SIM --> SING
    SIM --> DISK
    KEYS -->|"read at start"| SIM
    CKEYS -->|"read before each send"| SIM
    SIM -->|"marks and comments"| D1
    SIM ==>|"HTTPS with the key:<br/>words, never sound"| PROV
    SIM ==>|"HTTP, no key<br/>last in the order"| LOCAL
```

- **Speech, voice and singing never leave the PC.** What goes to an online provider is text.
- **The local model is the last choice**, used when the online ones fail. Change this with `--llm-order local,groq,gemini`. With `--llm-order local` only the local model is asked.
- **`run-sim` starts `llama-server`** if its model was downloaded, and stops it at the end. Ollama runs on its own.
- **With the round ESP32 board attached** nothing here changes: the board is only the face, microphone, speaker and buttons ([ADR 0005](adr/0005-device-front-end.md)).

## Case 2: the online simulator

The browser runs the toy. The Worker checks who is signed in, keeps each reviewer's toy memory, and holds the keys ([ADR 0004](adr/0004-hosted-simulator.md)).

```mermaid
flowchart LR
    subgraph browser["Browser · phone or desktop"]
        PAGE["Control page<br/>app.js"]
        WASM["The toy in WebAssembly<br/>core, brain, LlmChain"]
        SPEECH["Browser speech recognition"]
        VOICE["Browser voice"]
    end
    subgraph cf["Our Cloudflare Worker"]
        PROXY["/api/llm<br/>checks host and daily limit,<br/>adds the key"]
        API["/api/storage, comments,<br/>marks, runs, perf"]
        SECRETS[/"Worker secrets"/]
        AI["Workers AI binding<br/>no key"]
        DB[("D1")]
    end
    subgraph net["Other companies"]
        PROV["Gemini<br/>Groq and OpenRouter if a key is set"]
        STT["Google or Apple"]
    end
    PAGE <--> WASM
    PAGE --> SPEECH
    PAGE --> VOICE
    SPEECH -.->|"sound"| STT
    WASM ==>|"text, no key"| PROXY
    SECRETS --> PROXY
    PROXY ==>|"first choice"| AI
    PROXY ==>|"HTTPS with the key"| PROV
    PAGE --> API
    API --> DB
```

- **How a request travels.** The brain builds the same request as on the PC, with the provider's real address. The web version of `HttpClient` sends it to `/api/llm?url=…` and drops the authorization header. The Worker accepts three outside hosts, adds the matching key and passes the answer back.
- **Workers AI is different:** the Worker answers it itself through its `AI` binding, with one of two Llama models.
- **Which providers are on:** the page asks `/api/me`, which returns names only.
- **Limit:** 400 model calls a day for each reviewer (`LLM_CALLS_PER_DAY`). Asking for a list of models does not count.
- **Local models are not reachable from here.** Draft [PR 79](https://github.com/a-tsygankov/smart-toy/pull/79) proposes using a model server on the reviewer's own network.

**On December 23, 2026** two providers were on: Workers AI with `llama-3.3-70b-instruct-fp8-fast`, then Gemini with `gemini-flash-lite-latest`. In the newest saved comment from the page, Llama answered all four turns that needed a model, in 1.9 to 2.3 s. The last deployment set a Gemini key, but none for Groq or OpenRouter.

### Case 3: the online simulator on a desktop

Everything in the picture above holds. Only this differs, and most of it comes from the browser, not from the size of the screen:

| | Phone | Desktop |
|---|---|---|
| Toy's drawn face | 240×240 | 480×480 (window 900 px or wider) |
| Listening after the button is released | iPhone and iPad: 1.2 s of quiet, at most 4 s | 0.8 s of quiet, at most 2.5 s (Android too) |
| Speech recognition | iPhone: Apple. Chrome on Android: Google | Chrome and Edge: Google, as the page's help says. Safari: Apple. A browser with none: TinyASR. It can be chosen in any browser, and then the sound stays on the device |
| Voice | The phone's voices | The computer's or browser's voices; a "natural", "online" or Google one is preferred |
| Memory in the performance log | The toy's part only, except in Chrome | Whole page in Chrome and Edge |

## Where the keys come from

```mermaid
flowchart TB
    FILE[/"setup-secrets.local.ps1<br/>on the PC, never in git"/]
    ENV[/"Environment variables"/]
    CLOUD[/"cloud-secrets.local.env<br/>on the PC, never in git"/]
    subgraph local["Local simulator"]
        SEC["Secrets::load, Secrets::get<br/>sim_llm.cpp"]
        KP["knownProviders<br/>a provider is on if its key exists"]
        HC["Request with<br/>Authorization: Bearer"]
    end
    subgraph online["Online simulator"]
        SETUP["web/setup-cloudflare.ps1<br/>run once by the owner"]
        GH[/"GitHub Actions secrets"/]
        DEPLOY["web.yml<br/>wrangler secret put"]
        WS[/"Worker secrets"/]
        PROXY["worker.ts, llmProxy"]
    end
    ENV -->|"first"| SEC
    CLOUD -->|"second"| SEC
    FILE -->|"third"| SEC
    SEC --> KP --> HC
    FILE --> SETUP --> GH --> DEPLOY --> WS --> PROXY
```

| Name | Used for | Local: read by | Online: read by |
|---|---|---|---|
| `GROQ_API_KEY` | Groq | `sim_llm.cpp` | `worker.ts` (optional) |
| `OPENROUTER_API_KEY` | OpenRouter, `:free` models only | `sim_llm.cpp` | `worker.ts` (optional) |
| `GEMINI_API_KEY` | Gemini. Locally `GOOGLE_API_KEY` works too | `sim_llm.cpp` | `worker.ts` (optional) |
| `CLOUDFLARE_AI_TOKEN` or `CLOUDFLARE_API_KEY`, with `CLOUDFLARE_ACCOUNT_ID` | Workers AI | `sim_llm.cpp` | Not needed: `AI` binding |
| `CLOUDFLARE_API_TOKEN`, `CLOUDFLARE_ACCOUNT_ID` in `cloud-secrets.local.env` | Sending marks and recorded runs to D1, reading runs back | `sim_cloud_marks.cpp`, `sim_cloud_runs.cpp` | Not needed: `DB` binding |
| `CLOUDFLARE_API_TOKEN`, `CLOUDFLARE_ACCOUNT_ID` in GitHub | Deploying | | `web.yml` only |
| `SIM_PASSCODE` | Reviewers' sign-in | | `worker.ts` |

- A key is looked for in this order: an environment variable, `cloud-secrets.local.env` in the working folder (`NAME=value` lines; `--cloud-secrets` names another file), then `setup-secrets.local.ps1` in the working folder and up to five folders above it (`NAME = 'value'` lines). `--secrets FILE`, or the path in `TOY_SECRETS`, is read instead of both files. Files are read as text and never run.
- `CLOUDFLARE_API_TOKEN` is for D1 only and is never tried as a model key. A Workers AI token is used only with the account of its own file.
- The status light, the Language model panel and the start-up line name the source of each key, never the key.
- Not secret, but read the same way: `TOY_LLAMACPP_URL`, `TOY_OLLAMA_URL`, `TOY_LOCAL_LLM_MODEL`, `TOY_LOCAL_LLM_TIMEOUT_MS`.
- Inside the browser the brain is given the word `proxy` in place of each key, only to switch the provider on.
- Keys are never logged, and are not in marks, recorded runs or the performance log.

## Which models there are

| Job | Local simulator | Online simulator |
|---|---|---|
| **Understand the child** | Groq, Workers AI, OpenRouter, Gemini, then the local model | Workers AI, Gemini (Groq before and OpenRouter between them, if a key is set) |
| **Hear** | Parakeet TDT 0.6B v3, int8, by sherpa-onnx, on the processor | The browser's service |
| **Speak** | Supertonic 3, Piper, tiny-voca, system voices or a babble | The browser's voice, a babble, or captions only |
| **Sing** | CHiAKi DiffSinger (Russian and English), by ONNX Runtime; without it, the speaking voice is put on the tune | No singing model. With "Toy babble" the babble carries the tune; with the browser's voice the words are spoken and the tune is not heard |
| **Notice the child talking over the toy** | Signal processing in the core, no model | Not available |

All local models are downloaded once by `toy/tools/get-models` into `.toy-sim/` (`stt`, `tts`, `sing`, `llm`); the voices trained in this project are in `toy/voices/`. Without a download the toy steps down: typed words instead of recognition, a system voice instead of a neural one.

**Language models are chosen from each provider's current list**, not fixed in code, because free models change. `knownProviders` holds the wishes, best first:

| Provider | Takes the first it finds of |
|---|---|
| Groq | `gpt-oss-20b`, `gpt-oss-120b`, Qwen, Llama 4, Llama 3.3 70B |
| Workers AI | Gemma 3, Llama 3.3 70B, Llama 4 Scout, Mistral Small, Llama 3.1 8B. Online the Worker offers only the two Llama 3 models |
| OpenRouter | `gpt-oss-20b`, Gemma 3 27B, Llama 3.3 70B, Qwen, then anything free |
| Gemini | Flash-Lite, then Flash |
| llama-server, Ollama | `smart-toy` (the toy's own copy: Gemma 3 4B, 4-bit), then small models that speak Russian |

## One turn, from voice to voice

```mermaid
sequenceDiagram
    actor Child
    participant Hear as Recognizer
    participant Turn as LocalBrainLink
    participant Brain as Rules and safety
    participant Chain as LlmChain
    participant Model as Language model
    participant Voice
    Child->>Hear: speaks (typed words skip this)
    Hear->>Turn: text
    Turn->>Brain: are the rules sure of this answer?
    alt introduction, and the rules are sure
        Brain-->>Turn: yes, no model needed
    else rules unsure, or free talk or a game
        Turn->>Chain: words, situation, what is known
        Chain->>Model: one request
        Model-->>Chain: JSON: intent, facts, reaction, mood
        Chain-->>Turn: checked answer, or none
    end
    Turn->>Brain: text, and the model's answer if any
    Brain-->>Turn: what to say, screen, mood
    Turn->>Voice: text or song
    Voice-->>Child: sound and moving mouth
```

- **What a model is sent:** instructions for the child's age, grown-ups' notes and topics to avoid; what the toy knows about the child, the profile's fields, up to 20 memories picked for what is being talked about ([ADR 0017](adr/0017-memory-that-finds-old-facts.md)), the last four exchanges, the running game and the child's words.
- **What it is not sent:** sound, pictures, or a worrying message the toy set aside for a grown-up. A new worrying message can still reach a model: outside the introduction it is asked before the rules check the words.
- **After the answer** the brain checks it again for safety and age, and may drop the model's words and use its own ([ADR 0006](adr/0006-introduction-understanding.md)).
- **Lines for later.** At most once in eight turns, outside games, the first ready online model also writes a few greetings and praises. Nobody waits for them ([ADR 0012](adr/0012-talk-that-fits-the-moment.md)).

### When a provider fails

```mermaid
flowchart TB
    START["A turn needs a model"] --> NEXT{"Next provider that is<br/>not off or resting?"}
    NEXT -->|"yes"| ASK["Ask it"]
    NEXT -->|"none left, or time is up"| RULES["Built-in rules answer"]
    ASK --> OK{"Usable answer?"}
    OK -->|"yes"| DONE["Use it"]
    OK -->|"no"| REST["Rest it or switch it off,<br/>as in the table"]
    REST --> NEXT
```

| What happened | What the toy does with that provider |
|---|---|
| Key refused (401, 403) | Off until restart |
| Too many requests (429) | Rests as long as told, else 60 s; at least 1 h for a used-up day |
| No answer, or a server error | Rests 30 s |
| Unusable answer | Goes on to the next one; no rest |
| Local server not running | Rests 10 min |
| Local server too slow | Rests 2 min |

One online request may take 4.5 s, and all of them together 6 s. A local model has its own 10 s.

## What each control does

"Model" here means the language model.

| Control | Local simulator | Online simulator | Asks a model? |
|---|---|---|---|
| **Talk** | The PC's microphone, then Parakeet | Browser recognition, then its text | If the rules need help |
| **Type** | Text goes in as if heard | The same | If the rules need help |
| **Stop** | Silence, turn dropped | The same | No. A late answer is thrown away |
| **Mute** | Microphone off, typing works | The same | No |
| **Start over** (Memory and marks) | The toy forgets the child after a confirmation | The same | No, the rules know it |
| **Language** | Asked as a child would | The same | No, the rules know it |
| **LLM indicator, check** | Asks each provider for its model list | The same, through the Worker | A free request, no quota used |
| **Use the LLM** | Switches models on or off | Not there | No |
| **Voice, pitch** | Any installed voice, −4 to +12 | Browser voice, babble or captions; no pitch | No |
| **Mark** | Toy's memory, and D1 if its credentials are there | Toy's memory and D1 | Not at once. For a toy line it still remembers, the mark goes with later requests |
| **Conversations** | Written talks played to chosen models; saved in `.toy-sim/runs`, and in D1 when `cloud-secrets.local.env` is there. Shows the runs of both simulators | The same; saved in D1 for all reviewers, and counted in the daily limit | Yes, a separate toy asks one chosen model |
| **Performance** | Reads `.toy-sim/perf` | Reads D1 | No |

- **The light for Workers AI says less online.** The Worker answers that model list itself, so green means that the Worker is reachable, not that Workers AI has quota left.
- **One more model reads the results.** A scheduled Claude session reads new marks and comments, from both simulators, in D1 once a day and writes a [report](feedback-reports/README.md). It is not part of the toy.

## What can be swapped

Each part sits behind a small C++ interface, so one can change without the others.

```mermaid
classDiagram
    class BrainLink {
        <<interface>>
        turn()
        poll()
    }
    class Understander {
        <<interface>>
        understand()
        write()
    }
    class HttpClient {
        <<interface>>
        request()
    }
    class Recognizer {
        <<interface>>
        transcribe()
    }
    class Voice {
        <<interface>>
        start()
        poll()
    }
    class Singer {
        <<interface>>
        start()
        poll()
    }
    BrainLink <|.. LocalBrainLink
    LocalBrainLink --> Understander
    LocalBrainLink --> Recognizer
    LocalBrainLink --> Voice
    LocalBrainLink --> Singer
    Understander <|.. LlmChain
    LlmChain --> HttpClient
    HttpClient <|.. WinHttpClient : Windows
    HttpClient <|.. CurlHttpClient : Linux, macOS
    HttpClient <|.. WebHttpClient : online
    Recognizer <|.. ChildRecognizer : local
    Recognizer <|.. TypedRecognizer : online
    Voice <|.. VoiceBox : local
    Voice <|.. WebVoice : online
    Singer <|.. DiffSinger : local
```

| To change | Do this |
|---|---|
| Order of providers, locally | `--llm-order`, `--llm-local`, or `--llm off`. No code. To ask one of them first: the LLM light → "Change model", or `smart-toy models use gemini`; one model by name: `smart-toy models use gemini/<model>` ([commands](commands.md)) |
| Order of providers, online | The order in `knownProviders`. The page passes none of its own |
| The local model | `smart-toy models use` ([commands](commands.md)), `TOY_LOCAL_LLM_MODEL`, or point `--llm-local` at any OpenAI-compatible server. It is asked to answer without thinking first (`enable_thinking: false`) |
| Your own model server, in either simulator | The LLM light → "Change model" → "My own server". Only that server is then asked. The online page calls it from the browser, not through the Worker |
| Add an online provider | An entry in `knownProviders` (`toy/brain/src/llm.cpp`). For the online simulator also: `PROVIDERS` in `web/src/worker.ts`, the name in `toy_start` (`web_main.cpp`), and the key in `web.yml` and `setup-cloudflare.ps1` |
| Add a voice | Register it in `registerVoices` (`sim_speech.cpp`); it then appears in Settings |
| Another recogniser | Implement `Recognizer`; choose it in `main.cpp` |
| Another singer | Implement `Singer`; hand it over with `setSinger` |
| Move the brain to another computer | Implement `BrainLink` over the network. Planned ([ADR 0001](adr/0001-hardware-abstraction-layer.md)), not built |
| Other hardware | Implement the interfaces in `toy/hal/include/toy/hal/hal.hpp` |

## Who sees what

| Data | Local simulator | Online simulator |
|---|---|---|
| The child's voice | Stays on the PC | Goes to the browser's speech service; never to us |
| The child's words and profile | To the online provider that is asked, through none of our servers. Nowhere with `--llm-order local` or `--llm off` | Through our Worker to the provider |
| The toy's memory | `.toy-sim` | D1, by reviewer name |
| Marks, comments and their context (recent talk, model requests, pictures) | D1, when `cloud-secrets.local.env` is there | D1 |
| Recorded runs of written conversations, with the conversation | `.toy-sim/runs`, and D1 when `cloud-secrets.local.env` is there | D1 |
| Performance log, without words | `.toy-sim/perf` | D1, 90 days |

Gemini's free tier lets Google use requests to improve its products ([toy/README](../toy/README.md)). The online simulator is for grown-up reviewers only.

## Where to look in the code

| Part | File |
|---|---|
| Providers, choice of model, fallback, prompts | `toy/brain/src/llm.cpp`, `toy/brain/include/toy/brain/llm.hpp` |
| One turn | `toy/bridge/src/local_brain_link.cpp` |
| Whether to ask a model | `IntroductionScenario::wantsUnderstanding`, `certainty` in `introduction.hpp`, `introduction.cpp` |
| Local: assembly, keys, HTTPS | `toy/backends/sim/src/main.cpp`, `sim_llm.cpp` |
| Local: hearing, voices, singing | `sim_stt.cpp`, `sim_speech.cpp`, `sim_tts.cpp`, `sim_sing.cpp` in the same folder |
| Local: page and its server | `toy/backends/sim/ui/desktop.js`, `sim_ui_server.cpp`, [protocol](protocols/sim-ui-v1.md) |
| Online: the toy in WebAssembly | `toy/backends/web/src/web_main.cpp` |
| Online: page and Worker | `web/public/app.js`, `web/src/worker.ts` |
| Controls for both | `sim-ui/src/`, `web/public/toy-ui.js` |
| Written conversations | `toy/bridge/src/scenario_desk.cpp`, `scenario_run.cpp`, [ADR 0014](adr/0014-written-conversations-to-compare-models.md) |
