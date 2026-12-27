# smart-toy
Smart AI powered toy for kids

## One command for everything

`smart-toy` installs, updates, starts, stops and checks the models, the simulators, the tests and the deployment. It needs Node.js 22.19 or newer.

```powershell
.\smart-toy install       # once; macOS and Linux: ./smart-toy.sh install
.\smart-toy start
.\smart-toy models use    # choose the language model from a list
.\smart-toy help
```

**[Guide with all commands and scenarios](docs/commands.md)**

## Run the simulator with the older script

On Windows, from the repository root, after building once (see [Toy core and simulator](toy/README.md)):

```powershell
powershell -ExecutionPolicy Bypass -File toy\tools\run-sim.ps1
```

This starts the newest built `toy-sim.exe` with everything on: the saved child profile and memories (`.toy-sim`), the microphone, the LLM (keys from `cloud-secrets.local.env` or `setup-secrets.local.ps1`), and the saved voice and pitch. Options:

| Option | What it does |
|---|---|
| `-Voice piper-denis` | Start with this voice (add `--list-voices` to see the ids); saved |
| `-Pitch 5` | Raise every voice by this many semitones, −4..12 (default 3, a little cartoonish); saved |
| `-Lang en` | Speak English (`ru` is the default) |
| `-Forget` | Forget the child and start the introduction again |
| any `toy-sim` option | Passed through, for example `--classic-window` |

In the window: squeeze (hold Space) to talk, **V** next voice, **F4** voice list, **[** / **]** pitch down / up, **F3** what the toy remembers, **X** mark the toy's last line as wrong for the child, **F6** the marks, **G** plush or classic face, **F7** next mood, **B** age band. Models and voices are not in git: download them once with `toy\tools\get-models.ps1` (`toy/tools/get-models.sh` on Linux and macOS), which fetches speech recognition, the neural voices and the local LLM (Gemma 3 4B for llama.cpp, about 2.5 GB; `-NoLlm` skips it, `-Gpu vulkan` uses the graphics card) and lists what is missing. The tiny-voca-ru Supertonic voices are the exception: they are in the repository through Git LFS, so install [Git LFS](https://git-lfs.com) and run `git lfs install && git lfs pull` once.

## Prototype research

Start with the existing Waveshare round display and the Ubuntu home base. The first milestone is a toy that learns its name, sings a duet and remembers a corrected family joke the next day. The initial hardware is for adult-operated bench work.

| Document | Decision it supports |
|---|---|
| [Electronics and mechanical parts](docs/research/components.md) | Board selection, US sourcing, incremental budget and integration risks |
| [Bodies and kits](docs/research/bodies.md) | Buy a shell, sew one, or borrow a robot mechanism |
| [Which language model understands a child best](docs/research/llm-comparison.md) | Six models on 17 written conversations: understanding, safety, speed, cost |
| [Software and voice options](docs/research/software.md) | Firmware, local and cloud companions, RU/EN speech, vision and memory |
| [Russian and English speech engines](docs/research/speech-engines-ru-en.md) | Offline STT, TTS and wake word for the simulator, ESP32-S3 and Arm/Pi, with a pick per target |
| [Electronics and body handoff](docs/handoffs/hardware.md) | Turn the shortlist into a tested, dimensioned assembly |
| [Speech and vision handoff](docs/handoffs/perception.md) | Benchmark recognition, character voices and the camera game |
| [Companion and parent app handoff](docs/handoffs/companion.md) | Prove durable memory, supervision and offline play |
| [Architecture and thermals handoff](docs/handoffs/architecture.md) | XIAO ESP32S3 Sense toy, Ubuntu house brain, optional Pi house, capsule thermals, charging, checked parts and cost estimate |
| [Face rendering](docs/research/face-rendering.md) | The plush face with moods, and LVGL/ThorVG, Rive and GPU options for richer faces |
| [How elephants talk with their ears](docs/research/elephant-ears.md) | Ear gestures of real and animated elephants, and how the simulator's Trumbo uses them |
| [Fur for furry characters](docs/research/fur.md) | Three ways to draw a coat, by screen; fur that shows moods and can be stroked |
| [Architecture decisions](docs/adr/README.md) | Hardware abstraction layer so the same toy logic runs on ESP32 or Arm Linux (ADR 0001), and the desktop hardware simulator (ADR 0002) |
| [Hosted simulator](web/README.md) | The toy in the browser on Cloudflare for grown-up reviewers: sign in, talk or type, mark lines; each reviewer's toy memory is kept online ([ADR 0004](docs/adr/0004-hosted-simulator.md)) |
| [Toy core and simulator](toy/README.md) | Build and run `toy-sim` on Windows, Linux or WSL2: configurable round/rectangular display, mechanics, PC mic and speaker, and the RU/EN introduction scenario (name, toy nickname, age, favourite colour, favourite animal) |
| [Simulator in Rust](toy/backends/rust/README.md) | `toy-sim-rs`, a native window with no browser that runs the toy's WebAssembly ([ADR 0016](docs/adr/0016-a-desktop-simulator-in-rust.md)) |
| [Simulators, controls and models](docs/simulators-and-models.md) | Where LLM requests go and where the keys are, which models hear, speak and sing, and what can be swapped, for the local and the online simulator |
| [The smart-toy command](docs/commands.md) | Install, update, run, stop and check models, simulators, test conversations and the deployment |
| [Progress journal](docs/journal.md) | Evidence, provisional decisions and outstanding work |

## Implementation

[AI work plan, package dependencies, acceptance criteria and starter prompt](docs/superpowers/plans/2026-11-29-smart-toy.md)
