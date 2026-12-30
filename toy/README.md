# Toy core and hardware simulator

The portable toy core ([ADR 0001](../docs/adr/0001-hardware-abstraction-layer.md)) and the desktop simulator backend ([ADR 0002](../docs/adr/0002-toy-simulator.md)). Plan and next phases: [P09](../docs/superpowers/plans/packages/09-simulator.md). Models, keys and the way of a request: [simulators and models](../docs/simulators-and-models.md). One command builds, starts and tests all this: [`smart-toy`](../docs/commands.md); the steps below are the same by hand.

```
toy/
  hal/include/toy/hal/hal.hpp   HAL interfaces (no platform headers)
  core/                         toy core: state machine, reflexes, eyes, scenes, text, BrainLink
  brain/                        local brain: introduction scenario, RU/EN understanding, profile,
                                LLM understanding with provider fallback, child-safety checks
  bridge/                       the local brain behind the core's BrainLink
  backends/sim/                 simulator backend + toy-sim executable (SDL2)
  backends/web/                 the toy as WebAssembly: for the hosted page and for backends/rust
  backends/rust/                toy-sim-rs, a simulator in Rust with no browser (its own README)
  backends/esp32/               ESP32 front-end firmware (ESP-IDF) for the round AMOLED board
  front/                        the front end's portable logic (front link v1, device side)
  tests/                        core and brain tests, headless scripts
  tools/make_font.py            regenerates the Latin + Cyrillic bitmap font
```

## Build on Windows

Needs Visual Studio 2022 with the "Desktop development with C++" workload (it includes CMake). CMake downloads and builds SDL2 the first time if it is not installed.

```bat
cd C:\Workspaces\smart-toy
cmake -S toy -B build\toy
cmake --build build\toy --config Release
ctest --test-dir build\toy -C Release --output-on-failure --parallel 4
powershell -ExecutionPolicy Bypass -File toy\tools\get-models.ps1   # once: recognition, neural voices, local LLM, singing voice, about 4 GB
build\toy\Release\toy-sim.exe
```

Run `toy-sim` from the repository root so it finds `.toy-sim\stt` (or pass `--stt-dir`).

To start it with everything on (saved profile and memories, microphone, LLM keys from `cloud-secrets.local.env` or `setup-secrets.local.ps1`, the saved voice and pitch):

```powershell
powershell -ExecutionPolicy Bypass -File toy\tools\run-sim.ps1
```

It runs the newest built `toy-sim.exe` from the repository root (the console log is UTF-8, so Russian lines show in PowerShell); `-Voice piper-denis`, `-Pitch 5`, `-Lang en`, `-Forget` and any other `toy-sim` option can be added.

**Models and voices are not in git**, with one exception: the tiny-voca-ru Supertonic voices are trained here, so they are committed in `toy/voices/` through **Git LFS**. Install Git LFS before you clone (or run `git lfs install && git lfs pull` afterwards); without it the checkout holds small pointer files instead of the models, and `get-tts.sh` says so (it runs `git lfs pull` itself when Git LFS is installed). The build and the tests do not need these files. The recognition model, the neural voices and their runtime (about 1 GB on disk) live in `.toy-sim\stt` and `.toy-sim\tts`, and the local LLM (llama.cpp's `llama-server` and Gemma 3 4B, about 2.5 GB) in `.toy-sim\llm`; all three are ignored, so a fresh clone or another PC needs the one-time download above. `get-models` runs `get-stt`, `get-tts` and `get-llm` (each skips what is already there; `-NoLlm` / `--no-llm` leaves the LLM out, `-NoStt` / `-NoTts` the others) and then lists what is present; `-Check` (`--check` on Linux and macOS) only lists it and exits with 1 if something is missing. The speech files come from pinned releases on GitHub: sherpa-onnx v2.0.4 (runtime, Parakeet v3, Supertonic 3, Piper voices) and Piper 2023.11.14-2 (eSpeak NG for Windows). The LLM is Gemma 3 4B Q4_K_M from Hugging Face (`ggml-org/gemma-3-4b-it-GGUF`) and the newest llama.cpp build from GitHub (`get-llm.ps1 -Tag b13549` pins one; with an NVIDIA or other GPU, `get-models.ps1 -Gpu vulkan` (or `get-llm.ps1 -Gpu vulkan`) is several times faster than the default CPU build). The singing games sing with the CHiAKi DiffSinger voicebank (Russian and English, about 450 MB in `.toy-sim\sing`), which `get-sing` downloads from its official page (`-NoSing` / `--no-sing` leaves it out); it runs on the ONNX Runtime that comes with `get-stt`, and without it the toy sings with the voice it speaks with ([singing voice](../docs/research/singing-voice.md)). The Windows voices come with Windows: the script names the Russian ones it finds, and if there are none, add Russian with "Text-to-speech" in Settings → Time & language → Language & region (or, as admin, `Add-WindowsCapability -Online -Name Language.TextToSpeech~~~ru-RU~0.0.1.0`). The rest of `.toy-sim` is this PC's own state, not downloads: the child's profile and memories, the reviewer marks, the chosen voice and pitch, and the saved voice favourites (`brain.*.bin`); copy those files by hand to keep them on another PC.

**If the build fails on Windows:**

- *No C++ compiler in Visual Studio 2022.* Add the "Desktop development with C++" workload, or use another installed toolset, for example the VS 2019 Build Tools: `cmake -S toy -B build\toy -G "Visual Studio 16 2019" -A x64`.
- *SDL2 download fails with a certificate error.* Some CMake builds (for example the MinGW/WinLibs one on `PATH`) cannot verify HTTPS. Do not turn off TLS checks. Download `https://github.com/libsdl-org/SDL/releases/download/release-2.30.10/SDL2-2.30.10.tar.gz` with PowerShell (`Invoke-WebRequest`), unpack it (`tar -xzf`) into `build\deps`, and add `-DFETCHCONTENT_SOURCE_DIR_SDL2=C:/Workspaces/smart-toy/build/deps/SDL2-2.30.10` to the first `cmake` command.

## Build on Linux or WSL2

```bash
sudo apt install build-essential cmake libsdl2-dev   # or let CMake download SDL2
cmake -S toy -B build/toy -DCMAKE_BUILD_TYPE=Release
cmake --build build/toy
ctest --test-dir build/toy --output-on-failure --parallel 4
sudo apt install libespeak-ng1 espeak-ng             # Piper's phonemes and the fallback voice
sudo apt install git-lfs && git lfs install && git lfs pull   # the tiny-voca-ru Supertonic voices (Git LFS)
toy/tools/get-models.sh                               # once: recognition, neural voices, local LLM, singing voice, about 4 GB
./build/toy/toy-sim
```

On WSL2 the window and sound go through WSLg (Windows 11). A headless-only build without SDL: `-DTOY_SIM_WINDOW=OFF`. Configuring downloads the tiny-voca engine from GitHub (pinned by SHA-256) on Linux and macOS; offline, add `-DTOY_SIM_TINYVOCA=OFF` (the board's English voice is then left out).

## Build on macOS

Apple silicon or Intel, with the Xcode command line tools (`xcode-select --install`), CMake (`brew install cmake ninja`) and Git LFS (`brew install git-lfs`, then `git lfs install` and `git lfs pull` in the checkout, for the tiny-voca-ru Supertonic voices). CMake downloads SDL2 unless `brew install sdl2` has put it there; libcurl for the LLM comes with macOS. Configuring downloads the tiny-voca engine; offline, add `-DTOY_SIM_TINYVOCA=OFF`.

```bash
cmake -S toy -B build/toy -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/toy
ctest --test-dir build/toy --output-on-failure --parallel 4
toy/tools/get-stt.sh                                  # once: speech recognition, ~520 MB (universal sherpa-onnx)
toy/tools/get-tts.sh                                  # once: neural voices (optional; Piper needs brew install espeak-ng)
toy/tools/run-sim.sh                                  # or ./build/toy/toy-sim
```

The first time the toy listens, macOS asks whether the terminal app may use the microphone; allow it in System Settings → Privacy & Security → Microphone if you said no. The system voices come from macOS (`say`): `macos-milena` speaks Russian, and `toy-sim --list-voices` shows the English ones. Add voices in System Settings → Accessibility → Spoken Content → System voice → Manage Voices.

## Using the simulator

`toy-sim` opens its window through Edge or Chrome (without them, in the default browser): the same interface as the [hosted simulator](../web/README.md), with the toy at 480×480 or larger ([ADR 0010](../docs/adr/0010-one-interface-for-both-simulators.md)). The toy, its microphone, recognition and voice still run in `toy-sim`; the page is served to this computer only. The console prints its address. Closing the window ends the simulator.

- **Hold to talk**, or tap once to start and once more to stop. Space does the same. **Type** above the conversation instead, also while muted.
- **Stop, Mute, Mark** are beside it and never scroll away. The six indicators on top (toy, mood, LLM, microphone, voice, memory) open for details.
- **Settings** hold the voice, pitch, favourites, character, coat, age band, battery, temperature and the rest. **Memory and marks** shows what the toy knows, the marks (switch off or delete) and what still waits to be sent. **Help** explains every control, and each has a hint.
- **Mark** any line with its flag, or this moment with the button. A picture of the window goes with it unless you switch it off. Minimise the form to read the conversation; what you wrote stays until you save or discard it.

- **Conversations** plays written conversations with the models you choose, much faster than talk and apart from this toy, and compares the runs line by line ([ADR 0014](../docs/adr/0014-written-conversations-to-compare-models.md)). The runs are files in `.toy-sim/runs`; with `cloud-secrets.local.env` in place they are also sent to the hosted simulator's database, conversation included, and its runs show up here. Without a connection they wait. Only runs of the same conversation are compared, and an edited one counts as another. `--scenarios send` sends what waits; `--cloud-marks off` keeps everything on this computer.
- **Performance** reports the processor load, memory, answer times and every query to a language model, from a log in `.toy-sim/perf` kept 90 days and without anybody's words ([format](../docs/protocols/perf-log-v1.md)). `node web/perf-report.mjs .toy-sim/perf/*.jsonl` prints the same report.

`--ui-port N` changes the port (8770), `--no-open` only serves the page.

### The classic window

`toy-sim --classic-window` opens the earlier window. The toy's screen is on the left, its state on the right. These keys, and the ones named further down, work there only.

| Control | Does |
|---|---|
| Hold Space, or hold the mouse on the screen | Squeeze (talk while held, release to finish) |
| S | Physical stop: silence, drop the capture, release the ear servo |
| M | Mic mute switch |
| C | Camera shutter |
| Up / Down | Temperature ±1 °C (the toy rests at 50 °C and wakes below 45 °C) |
| Left / Right | Battery ±5% (the toy rests at 5% unless charging) |
| P | Charger on/off |
| R | Round / rectangular panel |
| + / − | Zoom |
| 1–5 | Display presets |
| F2 | Save the toy's screen as `toy-sim-N.png` |
| G | Face: plush, classic, goggle eye |
| I | Goggle eye panel: status, text (what the toy said last), back to the eye |
| F7 / Shift+F7 | Show the next / previous mood for a few seconds |
| T / H / K | Tap the toy (it giggles), long press (status page), shake it (dizzy) |
| J / Shift+J | Play the next character bit (giggle, yawn, look around...) / lively character on or off (`--calm` starts it off) |
| V | Next voice for the toy's language (it says hello in the new voice; saved) |
| Shift+V | Drop-down list of the voices over the panel: Up/Down or the mouse, Enter or a click chooses, Esc closes |
| Ctrl+V | Voice studio page: details of the model (engine, gender, languages, model files, licence), a model drop-down, a pitch slider (mouse or Left/Right), a name field and Save to keep the voice and pitch as a favourite, and the saved favourites (click or Enter makes one current, Delete removes it). Tab moves between fields; Esc closes |
| F4 | List of voices with their licences: Up/Down, Enter to choose |
| [ / ] | Voice pitch down / up one semitone, for every voice (it says a line at the new pitch; saved) |
| X | Mark the toy's last line as wrong for the child: 1–8 picks the reason, then type an optional note, `|`, and an optional better line; Enter saves |
| L | The conversation log: what the child and the toy said this run, newest at the bottom. Up/Down or a click picks one of the toy's lines (its last 64), Enter or a second click marks it like X; marked lines show the reason |
| F6 | The grown-up's marks: Up/Down, Space switches one off or on, Delete removes it |
| B | Age band: follow the age → 2 → 3–4 → 5–6 → 7–8 → 9–10 → follow the age (saved with the profile) |
| ? or F1 | Every key and what it does |
| Right mouse button | On the 3D characters: a drag over Trumbo's fur strokes it, a drag beside him (or on Piko and Momo) turns him |
| F8 / F9 / F10 | 3D character / material / quality. Trumbo's fur is drawn in layers by the graphics chip (OpenGL 3.3); without one, or when it is too slow, the processor draws him. **Shift+F10** switches between the two |
| Menu button | Top right of the panel: every key's action as a list, grouped like the F1 help, with each key beside it. Settings (mute, band, face, zoom...) keep the menu open so several can be changed; pages close it. It also switches two start options live: **laptop speaker** (`--laptop-speaker`; with no board linked it changes after the current line) and **LLM understanding** (off: the offline script; dimmed without keys) |
| Esc | Close the open page or list, else quit (asks first: Enter or Y quits, Esc or N stays). Closing the window, Cmd+W or Cmd+Q quits without asking |

By default the toy runs the **introduction scenario** (next section). `--brain parrot` makes it play each turn back instead, so you can hear the microphone → speaker path.

### Introduction scenario

The display shows a plush character's face: a ball of combed fur with big eyes, brows, cheeks, a nose and a mouth. While the toy talks, the mouth follows its voice: it opens with the loudness of what is being heard, is wider for bright sounds ("и") and rounder for dark ones ("о", "у"), and shows its teeth on hissing sounds ("с", "ш"). Each reply also carries a **mood** (happy, excited, sad, surprised, curious, sleepy, caring or neutral), picked by the LLM with its reaction or guessed from the reply. The face shows it while the toy talks and for a few seconds after. Listening widens the eyes and raises the brows, thinking looks up with one brow raised, and the favourite colour tints the fur. **G** switches to the first flat face (`--face classic`), **F7** steps through the moods, and `toy-sim --face-gallery faces.png` (with any `--preset`) writes a sheet of every mood and mouth shape. Background: [face rendering](../docs/research/face-rendering.md).

Between turns the character has a life of its own ([ADR 0007](../docs/adr/0007-character-behaviour.md), `toy/core/character.hpp`): it gets tired (slower blinks, yawns, dozes off sooner), bored (looks around, wiggles for attention), cheered up by happy replies and taps (a little smile that lasts), looks expectantly at the child while it waits for an answer and tilts its gaze if the child holds it without speaking. A tap giggles, five quick taps or a shake make it dizzy, and a long press held without talking shows the status page.

When the simulator starts, the toy introduces itself and gets to know the child, in Russian or English:

1. It says hello and asks the child's name, shows the name on the display and asks if it heard right ("нет, Даша" corrects it).
2. It asks the child to give it a name (the nickname), shows it and confirms it.
3. It asks the child's age and shows the number with that many candles.
4. It asks the favourite colour; the display turns that colour and the toy's eyes keep it from then on.
5. It asks the favourite animal, sums up what it learned and celebrates with confetti.

Everything is saved in the child's profile (`.toy-sim/brain.profile.bin`). Next time the toy greets the child by name, or carries on where it stopped. "Давай заново" / "start over" (or F5) makes a toy that knows the child ask whether it should really forget; a plain "да" / "yes" forgets the child and starts again; "говори по-английски" / "speak Russian" switches language, and so does a whole answer in the other language. If nobody answers a question, the toy asks once more after about 9 seconds and then waits for a squeeze.

**Talking to the toy.** Hold **Space** (or the mouse on the screen), speak into the PC microphone and let go: the toy recognises Russian or English speech with [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) and NVIDIA Parakeet TDT 0.6B v3, the pick from the [speech engine comparison](../docs/research/speech-engines-ru-en.md). The model runs offline on the CPU, about half a second for a short answer. Download it once (about 520 MB) from the repository root:

```bat
powershell -ExecutionPolicy Bypass -File toy\tools\get-stt.ps1
```
```bash
toy/tools/get-stt.sh        # Linux x64 or macOS
```

**A smaller one.** `get-stt.sh --tinyasr` (`get-stt.ps1 -TinyAsr`) gets [TinyASR](https://github.com/dkaraush/tinyasr) instead: Russian, English and Ukrainian, a 35 MB download, Apache-2.0 (its speech detector, Silero VAD: MIT). There is no ready library for it, so the script compiles one and needs git and [Rust](https://rustup.rs). Start with `--stt tinyasr`; without that, `toy-sim` uses it only when Parakeet is not there. TinyASR has to be told the language, so it listens in the toy's own and tries the other one when it hears nothing: "говори по-русски" and "speak English" work, but a Russian sentence said to an English toy can come out as nonsense. Parakeet has no such limit.

Parakeet goes to `.toy-sim/stt` (`lib/` and `model/`), where `toy-sim` finds it; `--stt-dir DIR` points elsewhere. The library is loaded at run time, so building needs no download, and without it the simulator still runs with typed answers. You can always type instead: press **Enter**, type what the child says (Cyrillic works) and press Enter again; typed words win over the microphone for that turn. `--stt typed` turns recognition off. Headless runs use typed and scripted words, unless `--stt sherpa` or `--stt tinyasr` is given.

**The toy's voice** is a setting of the brain (`toy/brain/voices.hpp`), the one the parent app will control later: the voice chosen for Russian and the one for English, saved in `.toy-sim/brain.voice.bin` ("start over" keeps it). Press **V** to hear the next voice, **Shift+V** or **F4** to pick from a list, or **Ctrl+V** for the voice studio, where named favourites (a voice for each language plus the pitch) are saved in `.toy-sim/brain.voice.favourites.bin`; `toy-sim --list-voices` prints them with their licences, `--voice <id>` starts with one, and `--say "Привет!" --speaker-wav hello.wav` renders one line to a file and prints how long it took. A voice that speaks both languages is used for both, so the toy keeps one character.

**Pitch.** Every voice is raised by 3 semitones by default, which makes it sound a little cartoonish. Press **]** or **[** in the window to go up or down one semitone (from −4 to +12; 0 is the voice as recorded), or start with `--pitch N`; the value is saved with the voice. The shift keeps the length of the line, so the mouth stays in time, and adds about 20–30 ms per sentence. Higher pitch also moves the formants, so +6 and up sounds like a small animated character; everything from 0 to +6 was still recognised word for word by Parakeet.

| Voices | Where from | Licence |
|---|---|---|
| Supertonic 3, ten speakers `supertonic-F1`…`F5`, `M1`…`M5`, Russian and English | `toy\tools\get-tts.ps1` (sherpa-onnx int8 export) | weights OpenRAIL-M (use restrictions, commercial use allowed), code MIT |
| Piper `piper-irina`, `piper-denis`, `piper-dmitri`, `piper-ruslan`, Russian | `get-tts`; phonemes from eSpeak NG (Piper's Windows build, GPL-3, simulator only) | Denis, Dmitri: data CC0; Irina: RHVoice data, licence unknown; Ruslan: CC BY-NC-SA 4.0, **non-commercial**; all fine-tuned from lessac (Blizzard 2013 terms) |
| Windows voices: Irina Desktop, and the OneCore Irina and Pavel (add more in Settings → Time & language → Speech) | Windows | licensed with Windows, this PC only |
| tiny-voca `tinyvoca-F2` (the AMOLED ESP32 front device's voice, [bench/voice-eval](../bench/voice-eval/README.md)) and `tinyvoca-M2`, English | `get-tts.sh` (model, about 10 MB); the engine is built into `toy-sim` from the commit the bench pins (macOS and Linux; `-DTOY_SIM_TINYVOCA=OFF` leaves it out) | engine, model and dizione phonemizer Apache-2.0; lexicon CMUdict (BSD-style) |
| tiny-voca-ru `tinyvoca-ru-F`, `tinyvoca-ru-M` ([egnch/tiny-voca-ru](https://huggingface.co/egnch/tiny-voca-ru)), Russian | `get-tts.sh` (model about 32 MB, plus its Python package in a virtual environment; needs Python 3.11–3.14) | model and code Apache-2.0, ruaccent stress data MIT; training data CC BY 4.0 (voices made with Qwen3-TTS) |
| tiny-voca-ru Supertonic `tinyvoca-ru-supertonic-F1`…`F5` (fp32, 21 MB) and `tinyvoca-ru-supertonic-int8-F1`…`F5` (the same weights in int8, 8 MB), Russian: tiny-voca-ru (4.5M) fine-tuned on Supertonic 3's five female voices, one model for all five (distillation; 2,000 Tatoeba sentences × 5 voices, ~5.5 h of Supertonic audio after alignment checks; 5,000 steps, 68 min on an M4 Max GPU). Parakeet v3 word error rate on 80 unseen lines: 0.6–1.6% (int8 0.8–1.4%, slightly different sound), against 2.2–5.1% for Supertonic F1–F5 and 1.0% / 1.4% for tiny-voca-ru F / M | in the repository (`toy/voices/tiny-voca-ru-supertonic/`, Git LFS: run `git lfs pull` once); `get-tts.sh` copies it to `.toy-sim/tts/tiny-voca-ru-supertonic/` (`model.onnx` fp32, `int8/model.onnx`; runs with tiny-voca-ru's Python package). Rebuild (about 2 h): `toy/tools/train-tinyvoca-supertonic/train.sh` | weights **OpenRAIL-M** (a Derivative of Supertonic 3 under its section I(e): pass on the licence and its Attachment A use restrictions, commercial use allowed), base weights egnch/tiny-voca-ru Apache-2.0 (licence and notice shipped next to the model; base trained on CC BY 4.0 data), tiny-voca-ru code Apache-2.0; text CC BY 2.0 FR (Tatoeba) |
| macOS voices: Milena (Russian) and the English ones, `macos-…` (novelty voices left out) | macOS (`say`) | licensed with macOS, this Mac only |
| `babble` | built in (tests, CI) | ours |

The neural voices run offline on the CPU through sherpa-onnx (the same runtime as recognition), about 1–2 s for a sentence on the first line and faster once loaded; Windows voices take about 0.35 s. Silence around speech is trimmed, and the mouth follows whichever voice speaks. Without the downloads the toy uses the Windows voices (macOS voices on a Mac, espeak-ng on Linux), as before. `--voice system` uses the OS voice, `--voice babble` the synthetic voice and `--voice none` captions only; headless runs use babble unless `--voice` says otherwise, and never save the choice.

**Understanding the child with an LLM.** Before the scenario answers, the brain can ask a language model what the child meant: which intent (an answer, yes or no, a correction, "start over", a language switch, off-topic chat), which facts (name, toy's name, age, colour, animal), and a short warm reaction in the child's language. So "это я, Маша, а ты кто?", "скоро шесть будет" or "такой как небо" work, an off-topic "у меня есть динозавр" gets a kind reply before the question is asked again, and after the introduction the toy chats freely. The scenario stays in charge of the flow; facts from the model win and the rule-based parsers fill the gaps. During the introduction the model is asked only when the rules are not sure of an answer (ADR 0006): a plain "Меня зовут Маша", "да" or "пять" is answered at once without a call, while "я девочка Маша", "как небо" or a question back goes to the model. After the introduction every turn goes to it. The simulator's log shows `llm: (not asked: the rules are sure)` for the turns it skipped.

**What the toy remembers.** Besides the introduction facts, the model picks out up to three new things per turn worth remembering about the child (family, friends, pets, likes, dislikes, activities, plans, feelings), each one short sentence: "Есть старший брат Петя.", "Завтра пойдёт с мамой в зоопарк." They are dated and de-duplicated (a longer version replaces a shorter one); up to 300 are kept in the profile. Addresses, phone numbers, surnames, school names, health details of people and blocked words are refused (a pet that is ill is kept, for a week). Each turn the toy looks up the ones that fit the talk, in Russian and English, and shows the model at most 20, so an old dinosaur is found again ([ADR 0017](../docs/adr/0017-memory-that-finds-old-facts.md)). Each fact is real, pretend, from a story, a dream or unsure, and one that is no longer true is marked so. The profile also fills up in talk and games: favourite food, toy, book, hero and more, family, friends, pets, and the games played most. A changed favourite ("теперь мой любимый цвет фиолетовый") updates the profile. The last four exchanges and the running game are kept in `brain.talk`, so a restart does not cut them off. `toy_memory_bench` measures how often the right fact is found. A concern is stored separately in the child's own words for a grown-up and is never sent to a model again. To check it: press **F3** in the window (PgUp/PgDn scroll, concerns in red), or run `toy-sim --show-memory` (add `--storage DIR` if you use one) to print everything and exit.

**Talking to the child's age** ([ADR 0003](../docs/adr/0003-age-adaptation-and-feedback.md)). The child's age picks a band: 2, 3–4, 5–6, 7–8 or 9–10+ (3–4 until the age is known; a year after the age was said, the toy counts the child a year older). The band sets how the model is told to talk (sentence length, words, topics, the kind of joke, an example reply), and every model reply is cut to it: at most 2–3 sentences of 5 (age 2), 8, 12, 15 or 20 words, few long words for the youngest, and no skeletons, monsters, death or war up to age 6. It also picks the built-in jokes and riddles ("Кто говорит «му-у»?" for a two-year-old, "Что можно увидеть с закрытыми глазами?" from seven), the number game's range (1–3, 1–5, 1–10, 1–20, 1–100) and how many animal clues are given. A grown-up can pin a band whatever the age: **B** in the window, `--band 3-4` (`auto` follows the age again).

**Marking what the toy said.** When a line was wrong for the child, press **X**, pick a reason (too hard, too easy, scary, rude, not funny, wrong for the age, wrong fact, other) and optionally type a note and a better line (`не поняла | Котик говорит мяу!`), up to 500 characters each; the box grows with the text and counts it. Rude, scary, not funny, wrong fact and other apply to every child in the family; too hard, too easy and wrong for the age only to this child. Marks are saved in `.toy-sim/brain.feedback.bin` ("start over" keeps them) and change what the toy says next: a marked built-in joke or riddle is never picked again, the notes and better lines go into the model's instructions, and a model reply that repeats a marked line is dropped. Marks can only make the toy stricter. **L** opens the conversation log, where any of the toy's recent lines can be marked the same way, not only the last one. **F6** lists the marks (switch off or delete), and `--show-memory` prints them.

**Marks go to the cloud too.** Each new mark is also sent to the hosted simulator's D1 database (`smart-toy-sim`, table `comments`, kind `mark`, user `toy-sim-local`), where the daily feedback analysis reads it next to the web reviewers' marks. It carries the toy's state and the conversation around the marked line; from the page also the toy's face and a picture of the window. The page sends comments on any other line, or on none, the same way (kinds `comment` and `general`); the toy does not learn from those. Credentials come from `cloud-secrets.local.env` in the working folder (the repository root with `run-sim.sh`; never committed, since `*.local.*` is ignored): `CLOUDFLARE_ACCOUNT_ID`, `CLOUDFLARE_API_TOKEN` (Account, D1, Edit) and, optionally, `D1_DATABASE_ID`. When the window opens it checks them and warns if the file is missing, a value is missing, or Cloudflare refuses them. A mark that cannot be sent waits in `.toy-sim/cloud-marks-outbox.jsonl` and is tried again: on its own after a while when the network was the problem (30 s, doubling up to 10 min), with the next mark, at the next start, and from **Menu → send waiting marks to the cloud now**. The file is read again before each try, so fixing it needs no restart. F6 shows how many marks wait and why. Each mark has a uid, so a retry never stores it twice. `--cloud-marks off` turns this off; headless runs leave it off unless `--cloud-marks on`. `--cloud-secrets FILE` and `--cloud-db ID` point elsewhere. The token is never printed.

**The toy as a file.** Memory and marks → "Save to a file" keeps everything the toy knows, with its dates; "Load from a file…" takes it back, here or in the browser simulator. Without the window, and with the simulator closed: `toy-sim --storage .toy-sim --export-state toy.json` and `--import-state toy.json` ([ADR 0019](../docs/adr/0019-the-toy-as-a-file.md)).

**Marks made before that.** `toy-sim --export-marks` (run from the repository root, with the same `cloud-secrets.local.env`) sends every mark saved in `.toy-sim/brain.feedback.bin` to the same table once and exits; `--storage DIR` points at another folder. The saved notes hold the line, reason, note, better line, child, band and day, but not the conversation, so the daily analysis treats them as marks without context. Running it again, or after the marks were already sent live, stores nothing twice. It exits with 1 and says why if some were not sent.

**Jokes, games and talk.** After the introduction the toy is a friend to talk to. It greets a known child by the time of day and how long they were away ("Доброе утро, Маша! Как спалось?"), sometimes with something it remembers, and offers a joke or a game ([ADR 0012](../docs/adr/0012-talk-that-fits-the-moment.md)). Its lines come in several wordings, and answers like "сам выбери", "может быть", "потом" or "что?" are understood. Say "расскажи шутку" / "tell me a joke", "загадай загадку" / "give me a riddle", "давай угадаем число" / "guess the number", "угадай животное" / "guess the animal", or just "давай играть" / "let's play" to choose. The toy also sings ([singing games](../docs/research/singing-games.md)): "давай споём" / "let's sing" (it sings a line and leaves the last word for the child), "спой колыбельную" / "sing a lullaby", "спой с днём рождения" (also "маме", "to Dad"), "спой песенку про меня" / "a song with my name", "давай в эхо" / "echo song" and "угадай мелодию" / "guess the tune" (it hums, the child names the song). `--sing list` lists the songs and `--sing N --speaker-wav song.wav` renders one. Songs are sung by the CHiAKi DiffSinger voice when `toy/tools/get-sing.ps1` (or `get-sing.sh`) has downloaded it (vocal: CHiAKi (DiffSinger); free to use with this credit, not redistributed here, see [singing voice](../docs/research/singing-voice.md)); `toy-sim` renders every song line in the background after start and keeps them in `.toy-sim/sing/cache`, so the first run is slow and later ones are instant. In finish-the-line and echo songs the toy listens by itself after each of its lines, with no squeeze: if the child sings (held notes), that counts, whatever the words; if no voice starts within about two beats (longer for the youngest), the toy sings the words itself and goes on ([ADR 0009](../docs/adr/0009-singing-together.md), step 1). "Давай споём вместе" / "sing together" sings the whole song with the child: the toy listens while it sings, turns its voice down while the child sings and comes back in, softly first, when the child stops (step 2; it first measures how much of its own sound the mic hears, and sings alone if the mic cannot hear while it plays). `--hands-free off` turns both off and brings back the squeeze; headless runs default to off. `--singer voice` sings with the speaking voice instead (also the fallback), `--sing-dir DIR` points at another copy of the voicebank and `--sing-gender G` (−1..1; −0.42 sounds like a boy) changes the singer's voice. Word games for the younger bands: "съедобное — несъедобное" / "can you eat it", "бывает — не бывает" / "silly or true", "доскажи словечко" / "finish the rhyme", "чей малыш" (детёныши) / "baby animals", "скажи наоборот" / "opposites", "назови ласково" (Russian only), "один — много" / "one and many" and "поиграем в цвета" (the screen shows a colour); each runs a few rounds for the child's band, then asks "ещё?". Talk games where every answer is welcome: "расскажи сказку" / "tell me a story" (a folk tale with a question at each step), "давай играть в доктора / в магазин / в космос" / "let's play pretend", "давай поиграем в что лучше" / "would you rather", "давай пофантазируем" (что было бы, если) and "давай сочиним сказку" / "let's make up a story" (one sentence each). For older children: "давай слова по цепочке" / "the word chain" (animals), "давай в города" / "play cities", "назови три" / "name three" and "я беру в поход" / "let's play picnic". Also "что лишнее" / "odd one out", "викторина" / "quiz", "слово на звук" and "давай посчитаем" / "let's do some sums" (the sum is shown on the screen; from 7 the toy notes how sums went and brings hard ones back after 1, 3, 7, 14 and 30 days, [ADR 0018](../docs/adr/0018-maths-practice-that-remembers.md)). From 7: "двадцать вопросов" / "twenty questions" (you think of an animal, the toy asks), "я буду спрашивать" / "let me ask" (the toy thinks of one, you ask yes/no questions), "тайное правило" / "the secret rule" and "как пишется" / "spelling" (two options on the screen). Movement games, taken on trust since the toy cannot see: "покажи носик" / "show me your nose", "повторяй за мной" / "copy me" (from 5 only with «пожалуйста» / "please") and "давай в замри" / "freeze" (the toy sings a line, then "Замри!"). In a riddle the toy says the child's guess back kindly and gives a hint, then a plainer one for the child's age (a choice of two up to 4, the first letter from 5, the number of letters from 9), and the answer after the third miss; "дай подсказку" / "a hint" asks for one, and "не знаю" gets one too; in the number game it says "больше" or "меньше"; in the animal game it gives one clue at a time. The child can turn any game round ([ADR 0013](../docs/adr/0013-games-that-follow-the-child.md)): "давай я тебе загадаю" / "can I tell you a riddle", "моя очередь" / "my turn", "я загадала число", "я расскажу шутку", "я расскажу сказку", "я спою тебе песенку"; the toy guesses, laughs or listens, says "не знаю" when it does not know, and "теперь ты" / "your turn" hands the turn back. In any game "другую" / "skip" gives another one, "давай другую игру" / "something else" changes the game, "посложнее" / "too easy" and "полегче" / "too hard" move it one age band, and "давай до двадцати" sets the range in the number game. "Ещё" / "again" plays again, "сдаюсь" / "I give up" shows the answer (in the other games "не знаю" does too), "хватит" / "stop" ends the game, and if nobody answers the toy asks once more. Everything works offline with built-in jokes, riddles and clues; with an LLM the toy also understands looser answers ("ёлочка", "is it a towel?"), may make up a new joke, and keeps chatting between games using what it remembers.

**Homework.** From age 7, "помоги с домашкой" / "help me with my homework" and then a sum: the toy asks for a try, gives hints one by one, and checks the answer itself ([ADR 0021](../docs/adr/0021-maths-homework-help.md)).

**Changing the model in the window.** Press the LLM light and then "Change model", or open Settings → Language model. "My own server" takes any OpenAI-compatible address, with an optional model and key; Test asks it for its models. The change counts from the next turn and is kept in `.toy-sim/llm.json` (the key is plain text there, readable only by you). Under "Default models" you can pick which one is asked first when several are set up; the others stay as the fallback. With your own server only that server is asked; when it fails, the toy follows its script. `--llm-local` and `--llm-order` win for one run.

**A local model as the fallback.** After the online providers (below), the toy asks a small model running on this computer, so it still understands the child and plays games with no internet, no keys or a used-up quota. It comes last because on the owner's PC Gemma 3 4B misread children far more often than Gemini Flash-Lite (journal, December 20, 2026); `--llm-order local,groq,gemini` puts it first, and then the child's words stay on the machine. `toy/tools/get-llm.ps1` (Windows) or `toy/tools/get-llm.sh` (Linux, macOS) downloads Google Gemma 3 4B instruct, 4-bit (about 2.5 GB; the small model that speaks Russian best on a laptop CPU), either for llama.cpp's portable `llama-server` in `.toy-sim/llm` (no installer; `run-sim` starts it on port 8080 and stops it on exit, `start-llm.*` starts it by hand) or into Ollama when Ollama is installed (as `smart-toy` with an 8k context, port 11434). `get-models` runs it too (`-NoLlm` / `--no-llm` skips it). toy-sim looks on both ports by default (`--llm-local off` turns that off, `--llm-local http://host:port` points at any other OpenAI-compatible server; `TOY_LLAMACPP_URL`, `TOY_OLLAMA_URL`, `TOY_LOCAL_LLM_MODEL` and `TOY_LOCAL_LLM_TIMEOUT_MS` do the same through the environment). It loads the model in the background at start. A local model gets 10 seconds per answer; when it is too slow it rests two minutes, and when no local server is running it is looked for again every ten minutes. On a CPU a 4B model answers in roughly 3 to 10 seconds; a GPU (`get-llm.ps1 -Gpu vulkan` or `-Gpu cuda`) makes that well under a second.

The online providers are tried in order, each on its free tier, through its OpenAI-compatible API: **Groq** (`GROQ_API_KEY`), **Cloudflare Workers AI** (`CLOUDFLARE_AI_TOKEN`, or `CLOUDFLARE_API_KEY` with Workers AI Read and Edit permissions, plus `CLOUDFLARE_ACCOUNT_ID`), **OpenRouter** (`OPENROUTER_API_KEY`, `:free` models only) and **Google Gemini** (`GEMINI_API_KEY`). The model is picked at start-up from each provider's current model list (for example `gpt-oss-20b` on Groq, Flash-Lite on Gemini), because free line-ups change every few months. A refused key turns a provider off for the run, a rate limit rests it (an hour for a used-up daily allowance), and when every provider fails the toy carries on with the offline script. Keys come from environment variables, then from `NAME=value` lines in `cloud-secrets.local.env`, then from `NAME = '…'` lines in `setup-secrets.local.ps1`, both in the repository root (read as text, never run, never committed); `--secrets FILE` is read instead of the two. The Language model panel shows where each key came from. No key is ever printed. `--llm off` uses the offline script only; headless runs default to off so CI stays deterministic.

Child safety does not rely on the provider. The prompt asks for one or two short, simple sentences and forbids scary, rude, adult, drug and weapon topics, personal details, secrets and meetings. The toy then checks every reply itself (`toy/brain/src/safety.cpp`): markup, emoji and links are stripped, blocked words or requests for an address, phone, password, photo or secret drop the reply in favour of the scripted line, and questions are removed except in free talk. If the child says they are hurt, scared, bullied or lost (an offline RU/EN list, plus the model's own flag), the toy answers gently, suggests telling a trusted grown-up, keeps its place in the conversation and logs a `concern` line for the parent.

Privacy: with the local model nothing leaves the computer. With an online provider the child's words, name and profile go to it. Google may use Gemini **free-tier** prompts to improve its products; Groq and Cloudflare state that they do not train on API inputs (check their current terms). Prefer those for a child's voice, or a paid Gemini tier.

### Options

```
--preset gc9a01|amoled175|st7789|square240|pi-hdmi|round480
--size 480x480  --shape round|rect
--classic-window  --scale 2   --ui-port 8770   --no-open
--mic device|tone|silence   --mic-wav input.wav   --speaker-wav out.wav
--script events.txt   --status   --storage DIR   --no-sound   --volume 70
--headless   --duration MS   --screenshot frame.png
--brain intro|parrot   --lang ru|en   --voice auto|system|babble|none|<id>   --pitch N   --forget
--list-voices   --tts-dir DIR   --say TEXT   --sing N|list   --singer auto|voice   --sing-dir DIR   --sing-gender G
--seed N                headless: vary the jokes and wordings (the same N repeats the same talk)
--now 2026-12-23T08:10  pretend it is this local time; greetings follow the clock (ADR 0012)
--hands-free on|off   --duplex on|off   --echo DB
--llm auto|off   --llm-order groq,cloudflare,openrouter,gemini,local   --llm-local auto|off|URL   --secrets FILE   --show-memory   --export-marks   --export-state FILE   --import-state FILE   --import-dates keep|now
--band 2|3-4|5-6|7-8|9-10|auto
--perf-log on|off|auto
--scenarios all|list|IDS   --scenario-llm script,toy,groq,gemini/MODEL   --scenario-repeat N   --scenario-every-turn   --scenario-patient   --scenario-file FILE   --scenario-out DIR
--device   --device-port 8765   --device-token TEXT   --device-name TEXT   --device-style eye|plush|classic
--no-discovery   --keep-display
```

`toy-sim --help` lists them all. The turn counter and other stored blobs live in `.toy-sim/` (`--storage ""` keeps them in memory).

### Talking without a squeeze

With a speech recogniser `toy-sim` listens by itself ([ADR 0011](../docs/adr/0011-talking-over-the-toy.md)). It pauses between phrases, keeps the microphone open while it talks, and filters out its own voice. Talk over it and it stops; say "ага" and it goes on; say "тихо" or "подожди" and it waits for you. Turn it off with "Talk without a squeeze" in the settings or `--duplex off`. If the PC's speaker is very loud or distorts, lower the volume or speak in the pauses.

In scripts, with `--duplex on --mic silence`: `speaking+1200 over 900 подожди` says the word for 900 ms, 1.2 s after the toy starts a line; `listening+500 over 300 да` waits for the open microphone. `--echo -10` puts the toy's own voice into the simulated microphone. Example: `tests/scripts/duplex_ru.txt`.

### Device mode: the ESP32 round display as the toy's face, ears and voice

`--device` makes `toy-sim` wait for a front device (the ESP32 round-screen board, maybe inside the minion toy) on the home Wi-Fi. While one is attached, the device's microphone feeds the turn and speech recognition, the toy's voice plays on the device's speaker, and the device draws the face from `eye`, `scene` and `caption` messages; the core, the brain, STT, TTS and the LLM stay on the laptop. The window keeps showing the face as a preview at the device's panel size, and the PC microphone and speaker stand aside until the device leaves. Protocol: [front link v1](../docs/protocols/front-link-v1.md) ([ADR 0005](../docs/adr/0005-device-front-end.md)). The board sets its own speaker to the toy's volume (`--volume`, default 70) up to its own cap (90 unless changed over USB with `front volmax`); the voice is sent to it unscaled, so the volume is applied once.

```
toy-sim --device                         # window; or add --headless --brain parrot to test the audio path
toy-sim --device --device-token 7f3a...  # only a device that knows the token may attach
```

- It listens on `ws://<this PC>:8765/v1/device` and broadcasts a UDP beacon on port 47800 once a second, so the device finds it without an address. The window's right panel shows the address while it waits, then the device's name, IP, round-trip time, Wi-Fi signal and frame counts.
- **Windows firewall:** the first run asks whether to allow `toy-sim`. Allow it on **private** networks (inbound TCP 8765 and UDP 47800), or the device cannot connect. If the laptop's Wi-Fi is set as a public network, discovery will not work; give the device the address instead.
- One device at a time. A device that reconnects (reboot, Wi-Fi drop) replaces its old link; a different device gets `busy` while the first is alive. If the link drops mid-squeeze the toy lets go by itself.
- Device inputs map to the HAL: `squeeze_down/up`, `stop` (the device has already silenced itself), `mute_on/off`; `status` sets the battery, charging and temperature the core sees. The ear servo angle goes out as `motor` messages.

**No hardware?** `toy-fake-device` speaks the same protocol: it finds `toy-sim`, squeezes, streams a tone or a WAV as its microphone, plays the reply in real time (with `speaker_status` reports) and writes what it heard to a WAV.

```
toy-sim --device --brain parrot                       # in one terminal
toy-fake-device --tone 300 --hold 1500 --turns 2 --out reply.wav
toy-fake-device --wav hello.wav --stop-after 400      # press stop 0.4 s into the reply
```

CI runs both, as two processes over loopback (`sim_device_fake`), and `toy_device_link_tests` covers the WebSocket codec, the audio header, hello checks (token, version), discovery and a whole turn through the pump.

### Scripts and headless runs

A script is a list of `<when> <command> [arg]` lines, used by CI and for repeatable demos. `<when>` is absolute milliseconds, `+N` (N ms after the previous line) or `idle+N` (N ms after the toy has finished talking):

```
200   squeeze 1100      # hold for 1.1 s (or squeeze_down / squeeze_up)
1600  temp 62           # also: battery N, charging 0|1
1700  shape rect        # also: resize 320x240
1800  screenshot a.png
2500  stop              # also: mute_on/off, shutter_close/open, quit
idle+600 child Меня зовут Маша   # squeeze, "say" the words, let go
+3000 screenshot name.png
idle+300 mark not_funny|не поняла|Котик говорит мяу!   # a grown-up marks the toy's last line
idle+300 band 7-8               # pin the age band (auto: follow the age)
+0    face eye          # plush | classic | eye
+500  panel info        # goggle eye panel: face | info | text
+1500 text Привет!      # the goggle eye shows these words
```

`--headless` runs without a window or sound card on a virtual clock, as fast as the CPU allows, prints the conversation (`toy` and `child` lines) and a `summary` line with the profile at the end. It stops a second after the script ends and the toy is quiet. See `tests/scripts/` (`intro_ru.txt`, `intro_en.txt`, `marks_ru.txt`, `eye.txt`) for examples.

### Written conversations from the command line

`toy-sim --scenarios all --scenario-llm script,groq,gemini --scenario-repeat 3` plays every built-in conversation three times with each model, prints each talk with what was expected and keeps the records where the window's Compare page finds them. `--scenarios list` names them, `--scenario-file` takes a file of your own ([format](../docs/protocols/scenario-run-v1.md)).

## Rules for the core

- `toy/core` includes only `toy/hal/hal.hpp` and the C++ standard library. No SDL, ESP-IDF or Linux headers; CI builds it without them.
- Behaviour goes in the brain, not the core (ADR 0001). The core hands finished turns to a `BrainLink` and plays and shows what comes back; each `BrainLink` call maps onto one P01 message. `toy/brain` depends on nothing but the standard library (no HAL, no core), so a scenario is plain text in, text and a display scene out, and can be unit-tested or ported to the house brain.
- The brain says *what* to show (a name, a number, a colour, confetti); the core decides *where*, for whatever panel size and shape the backend reports.
- The core must not block; backends report capabilities (display size and shape, sample rate) and the core adapts.
- Simulator results are *simulated* evidence. They do not prove I²S timing, SPI frame rate, acoustics in the plush, servo load or temperatures.
