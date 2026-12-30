# Progress journal

## November 29, 2026 · sourcing and software research

- Reviewed the initial repository, manufacturer and seller listings, upstream board code and license/model cards. Published the [hardware](research/components.md), [body](research/bodies.md) and [software](research/software.md) comparisons.
- Confirmed the upstream Xiaozhi source tree contains the exact Waveshare board. Inspected its codec and display config. Confirmed ElatoAI has Deno, FastAPI and Cloudflare backends and an MIT license at the recorded commit.
- Provisional decisions: reuse the Waveshare and existing Ubuntu host, start with squeeze-to-talk, benchmark free speech separately from game commands, and mock up a 16-inch unstuffed alien before selecting a custom carrier. Try a one-shot color game before open-ended vision.
- Pending evidence: accessible GPIO on the owned revision, camera/servo interference, fit and acoustics under stuffing, actual stock at checkout, Russian nickname recognition in the target age range, voice preference and redistribution terms. No components purchased or flashed and no child recordings collected.
- Next experiments: [hardware and fit](handoffs/hardware.md), [speech and vision](handoffs/perception.md), and [durable memory and parent controls](handoffs/companion.md). Record future results here with date, source revision, hardware, measured result and resulting decision.

## November 29, 2026 · implementation planning

Published the [master plan](superpowers/plans/2026-11-29-smart-toy.md) and eight work packages. P01 contracts/simulation and P06 mechanical mock-up can start immediately. The planned deployment targets, commands and tests are specifications for future implementation.

## November 29, 2026 · architecture and thermals

Published the [architecture and thermals handoff](handoffs/architecture.md). Provisional decision: the toy board becomes a XIAO ESP32S3 Sense with a separate GC9A01 round LCD and a MAX98357A amplifier, running half-duplex audio. The Ubuntu house stays the brain and a Pi 4 is an optional alternate house. Charging moves to an external charger with a thermistor input. Squeeze-to-talk comes first; wakeword is phase 2. The owned Waveshare AMOLED-1.75 is no longer the toy board and stays untouched. Pending evidence: pin map against the Sense schematic, camera sensor revision, combined audio/display/camera streaming, the 60-minute stuffed thermal test, RSSI inside the body and the stage-by-stage latency budget. The master plan, P04 and P06 still name the Waveshare board and need updating.
- Revision 3 of the architecture handoff checks part numbers and adds US store links (§9). Findings: the Sense camera is now OV5640 (or OV3660), not OV2640; the V1.51 schematic shows an SGM40567 charger at about 110 mA with no thermistor; Seeed's Round Display uses all 11 XIAO pads, so the Waveshare 1.28-inch module (SKU 19192) stays the eye display. Out of stock on November 29: DigiKey XIAO, Adafruit 1781 cell, SG92R servo and Adafruit 166 FSR. The $13.90 XIAO price in the component research is outdated; Seeed lists $18.90. An 8 GB Pi 4 now costs $165–190, close to a Pi 5.
- Aligned the master plan, P04 (device), P06 (mechanics) and the hardware handoff with the XIAO decision: 16 kHz half-duplex audio, same-socket JPEG stills, external thermistor-monitored charging, the rigid capsule and the full 11-pad allocation.
- Added a lowest-reasonable cost estimate to the architecture handoff §9. Electronics come to about $81 and the battery-powered toy with shell and small parts to about $120–140, before tax and shipping. A USB-powered bench build is about $52 in electronics.

## December 4, 2026 · on-device voice on the Waveshare AMOLED-1.75

- **Hardware and source.** One Waveshare ESP32-S3-Touch-AMOLED-1.75 (ESP32-S3 rev v0.2, N16R8), ESP-IDF 5.5.6, BSP 3.0.1. Source revision: branch `anapsix/esp32-voice-app-eval-115149` on `bf92c40`. Engines pinned in `bench/voice-eval/fetch_deps.sh`.
- **Backup.** The full 16 MB factory flash was backed up before flashing (SHA-256 `8f0249a2…e7b698`, under `~/esp-backups/`). `bench/voice-eval/tools/restore.sh <port>` restores it. This board was reflashed despite PR #1's "leave untouched" note, because this evaluation asked for it.
- **Built.** The Listen / Answer / Stop app ([bench/voice-eval](../bench/voice-eval/README.md)) uses Oído v2b streaming ASR and sanoTTS int8 TTS (en_US Kristin) with espeak-ng G2P, all on the chip.
- **Measured.**
  - ASR: RTF 0.74–0.83; 200 ms of compute after the end of speech, on top of the 800 ms pause.
  - TTS: RTF 0.37–0.45; first audio 0.46–0.80 s.
  - TTS → ASR loopback: WER 0.31 (18/58 words).
  - Live mic, two phrases from a laptop speaker: one recognized correctly.
  - Speaker playback: not heard, because no speaker is attached to the MX1.25 connector.
- **Fixed.**
  - sanoTTS: split weight-staging and activation arenas (RTF 0.75 → 0.37); guard against an upstream duration-model saturation, confirmed bit-exact on the host, that stretched one sentence from 4.5 s to 18.6 s.
  - Audio: codecs opened once at boot, full duplex at 16 kHz, with a sinc resampler.
  - Display: small internal draw buffers.
- **Decision.** Keep Oído v2b + sanoTTS as the baseline. Before choosing models, record 20 to 30 real utterances at toy distance on the microSD card and score them. Treat internal SRAM (6 KB free at idle) as the binding constraint for adding features. Both model families are non-commercial; tiny-voca (Apache-2.0) is the licensing fallback for TTS. Recordings stay on the card and out of git.

## December 4, 2026 · toy voice: tiny-voca F2 replaces sanoTTS

- **Choice.** Seven female voices were rendered on the same three toy sentences on the Mac (sanoTTS current, heart, heart-nano, amy and hfc; tiny-voca F2; Ito), each at normal and +20 % pitch. The owner preferred **tiny-voca F2**, which is also the only Apache-2.0 option. For the test the toy is a cat called Kitty; the canned replies speak as her.
- **Hardware and source.** Same board and IDF as above. tiny-voca `272c24d`, model from HF `ngxson/tiny-voca-esp32s3` at `40b9e14`; both pinned in `bench/voice-eval/fetch_deps.sh`.
- **Fitting it.**
  - Flash: the upstream phonemizer data (5.4 MB) does not fit next to Oído. The lexicon was trimmed from 3.4 MB to 475 KB: entries the unknown-word model already reproduces are dropped, and the 5,000 most frequent English words are kept. Every one of the 125k lexicon words and all test sentences give the same phonemes as the full lexicon; 646 of 31,868 common words outside it (2 %) come out differently. Oído v2a (7.7 MB) no longer fits; v2b stays.
  - PSRAM: dizione is patched to read its 1.8 MB unknown-word model in place from flash (identical output), so the phonemizer needs 1.1 MB instead of 3.7 MB at boot.
  - Internal SRAM: the engine's per-layer tables take 114 KB; 44 KB stay free at idle (6 KB with sanoTTS).
- **Measured on the board.**
  - TTS → ASR loopback: **WER 0.086** (5/58 words; 4 of the 5 are word splits such as "to day"), against 0.31 with sanoTTS.
  - Speed: RTF 1.37–1.43 per sentence when speaking (upstream reports the same, about 1.33), 1.8–2.0 in the self-test (the caller shares core 1 with the engine's worker). Phonemizing takes 8–30 ms per sentence. First audio 0.99 s for a reply starting "Hello!".
  - Because synthesis is slower than real time, a reply plays sentence by sentence with a pause between sentences: 2 underruns in a 3-sentence reply, consistent with one per sentence boundary. The engine's vocoder runs faster than real time; gap-free sentences have not yet been checked by ear (no speaker attached).
  - ASR: the weight cache in PSRAM shrank from 1.2 MB to 0.34 MB; ASR RTF in the loopback stayed at 0.79–0.84.
- **Decision.** tiny-voca F2 is the toy voice for further tests. Next: listen through a real speaker, and if the pauses between sentences are too long, try moving the most-used weights to PSRAM (upstream estimates about 2x on the matrix products).

Live check, same day: three short questions spoken at the board were all misheard (6 word errors in 10 words: "what's your name" → "what's your mean", "how are you" → "how i", "how are you doing" → "i am how you doing"), so none of Kitty's canned replies fired. Replies started 1.6–2.2 s after the Answer button, with no pauses (one sentence each). Recordings are in `bench/voice-eval/recordings/sd-20261204/` (not in git).

Follow-up: Kitty's replies now match on keywords instead of exact phrases (`firmware/main/reply.c`). All three misheard takes above now get the right canned line; a Mac test covers them plus 12 other phrases, including ones that must not trigger a line ("how many apples are there…"). Flashed (app only) and spoken on the board: "Meow! My name is Kitty, and I am your cat." first audio 989 ms, RTF 1.38. Not yet retried live by voice.

Live retry by voice, turn 0056: "do you wanna play with me" was heard as "do when i play with me" (2 of 6 words wrong), and the keyword match still gave Kitty's play line. First audio 804 ms after Answer; the 3-sentence reply (4.4 s) had 2 underruns, one per sentence break.

## December 14, 2026 · hardware abstraction layer

- **Context.** The toy board may move from the ESP32-S3 to a Raspberry Pi or other Arm Linux board for performance. Toy logic must be reusable across boards.
- **Decision (accepted, option D).** [ADR 0001](adr/0001-hardware-abstraction-layer.md): a portable C++ toy core (state machine, turn queue, P01 client, offline reflexes) over small HAL interfaces with `esp32`, `linux` and `host` backends, and all behaviour (dialogue, games, memory, speech) behind the P01 protocol so it can run on the house or on a Linux board inside the toy. Options compared: C++ HAL alone, protocol boundary alone, a cross-platform script runtime (Moddable XS or WAMR), and the layered design.
- **Pending.** Loopback P01 latency and reflex latency on a Linux backend.

## December 14, 2026 · hardware simulator

- **Decision (accepted, option A).** [ADR 0002](adr/0002-toy-simulator.md): simulate the toy with a native desktop `sim` HAL backend on SDL2. Compared with WSL2 or a VM running the `linux` backend, QEMU for Arm/Pi, Espressif QEMU and Wokwi for the ESP32, and a WebAssembly browser build. No VM or emulator simulates the round LCD, mic, amplifier or servo, so the fakes are needed anyway; emulators join CI later (P09 phase 5).
- **Built (simulated evidence).** `toy/`: HAL interfaces, the first core slice (squeeze-to-talk, half-duplex playback, stop, mute, heat and battery rest, dimming, blinking eyes, persisted turn counter, parrot playback until P01) and `toy-sim` with a configurable round or rectangular display, keyboard/mouse mechanics, ear servo gauge, PC mic and speaker, WAV in/out, scripts, PNG screenshots and a headless mode. 11 core tests and 2 scripted headless runs pass with GCC 13 and Clang on Linux, with and without SDL. Windows build runs in CI (`.github/workflows/toy.yml`).
- **Plan.** [P09](superpowers/plans/packages/09-simulator.md) added to the master plan. Architecture handoff revision 4 adds §10 on software layers and the simulator.
- **Pending.** Windows build confirmed on the owner's PC; P01 client and mock brain; simulator latency baseline for squeeze-to-eyes and stop-to-silence.

## December 14, 2026 · Russian and English speech engines

- **Question.** Which compact offline STT, TTS and wake-word engines handle both Russian and English on the simulator (Windows/Linux), the ESP32-S3 and Arm Linux boards?
- **Method.** Model cards, release notes and sherpa-onnx pages only; no new measurements. Published in [speech engines RU/EN](research/speech-engines-ru-en.md).
- **Findings.**
  - New since the November software research: GigaAM v3 (Russian, MIT), T-one (Russian streaming, Apache-2.0), Parakeet TDT 0.6B v3 (25 languages incl. RU and EN, CC-BY-4.0), a streaming Zipformer Vosk RU model, Supertonic 3 (31 languages, OpenRAIL-M), Kokoro-ru and Silero v5 (Russian only).
  - Moonshine, Oído, Pocket TTS, tiny-voca and Picovoice Cheetah have no Russian.
  - On the ESP32-S3 only the wake word is available in Russian (ESP-SR WakeNet10 `wn10_ru_privetesp`, or a custom microWakeWord model). ESP-SR MultiNet commands are Chinese/English only.
- **Provisional decision.** Use sherpa-onnx as the single speech runtime behind the brain's `Stt`/`Tts` interfaces on the simulator, the house and any Arm board. The ESP32 stays a thin client for speech.
- **Pending.** WER and latency of Parakeet v3, GigaAM v3, T-one and Vosk streaming RU on toy-distance recordings in the simulator; a blind listening test of Supertonic 3, Kokoro, Piper, Vosk-TTS and Silero v5; Silero v5 and Kitten TTS licence terms; Oído weight licence at the pinned commit.

## December 14, 2026 · child introduction scenario on the simulator

- **Asked.** A sample voice and display interaction with a child for the simulator, portable to hardware later: introduction, the child's name, a nickname for the toy, age, favourite colour and more, in Russian and English.
- **Built (simulated evidence).**
  - Core: a `BrainLink` seam (one call per P01 message), Thinking mode, answer timeout, display scenes (name caption, age with candles, full-panel colour, confetti) and eyes tinted with the favourite colour. Latin + Cyrillic bitmap font generated from DejaVu Sans (`toy/tools/make_font.py`).
  - `toy/brain` (no HAL, no core): rule-based RU/EN understanding of short answers, the child profile, and the introduction scenario: hello → name (confirm, "нет, Даша" corrects) → toy nickname (confirm) → age → favourite colour → favourite animal → summary. Recall by name next time, resume after an interruption, re-prompt once on silence, "давай заново" / "start over", language switch.
  - `toy/bridge`: the scenario in-process behind `BrainLink`, with `Recognizer` and `Voice` interfaces and the profile in HAL `Storage`.
  - Simulator: typed child words (Enter), scripted `child` lines with `idle+N` timing, OS voice (Windows SAPI via PowerShell, espeak-ng on Linux) or a synthetic babble voice, conversation panel, `--brain`, `--lang`, `--voice`, `--forget`.
  - Talking face (owner's feedback: a cartoon face that articulates while speaking): a mouth under the eyes opens with the loudness of the audio being heard and turns wide or round with its zero-crossing rate; it smiles when idle, says "o" while listening and "hmm" while thinking. The babble voice now has short consonant closures so the mouth closes between syllables.
  - Real speech recognition (owner's feedback "the simulator doesn't hear me"): sherpa-onnx v2.0.4 with Parakeet TDT 0.6B v3 int8 (RU+EN, ~490 MB) on the PC microphone. The library is loaded at run time from `.toy-sim/stt`, filled by `toy/tools/get-stt.ps1` / `get-stt.sh`, so builds need no download; recognition runs on a worker thread; typed words still work and win for their turn. Checked on Linux with espeak-ng Russian "Меня зовут Маша" → "Меня зовут Маша." and the model's English sample, about 1 s per turn on the container CPU (not a benchmark).
- **Tested.** On Linux (GCC 13, Clang; with and without SDL): 7 CTest suites pass, including brain unit tests (with a check that the mouth opens and closes more than 20 times during the greeting and is shut when quiet) and headless RU and EN introduction runs. The window was run under Xvfb with espeak-ng: scripted answers, a typed Cyrillic answer, resume after restart and the silence re-prompt all worked. Built and run on the owner's Windows PC (VS 2019 toolset): 6/6 tests pass and the Russian SAPI voice Microsoft Irina speaks.
- **On the owner's PC.** Built with the VS 2019 Build Tools toolset (VS 2022 Enterprise has no C++ workload) and a locally downloaded SDL2 (the MinGW CMake on `PATH` fails HTTPS verification); both workarounds are in `toy/README.md`. 7/7 tests pass. `get-stt.ps1` downloaded the runtime and model (about 690 MB unpacked); a SAPI-spoken "Меня зовут Маша" was recognised word for word. The first recognition took about 15 s, so the simulator now warms the model up on a worker thread at start.
- **Decision.** The simulator uses Parakeet v3 through sherpa-onnx for recognition; typed and scripted words remain for tests and as a fallback. The C++ scenario is the reference for P03's house dialogue.
- **Pending.** Speech recognition on the owner's PC mic; a sherpa-onnx voice (TTS) after the listening test; real child utterances for names and nicknames; font memory and scene draw time on the ESP32-S3.

## December 14, 2026 · LLM understanding of the child

- **Asked.** Let an AI analyse what the child says, using the API keys in `setup-secrets.local.ps1` and current free-tier models, with fallbacks.
- **Keys found.** The file first held only a Cloudflare account token without Workers AI permission (`/accounts/{id}/tokens/verify` active, AI endpoints 403). The owner then added `GEMINI_API_KEY`. Values were never printed or copied; only names and HTTP status codes were checked.
- **Free tiers (web search, December 2026; third-party figures conflict, check each console).** Cloudflare Workers AI: 10,000 neurons a day, a custom token needs Workers AI Read and Edit. Gemini: Flash and Flash-Lite are free with low daily request caps (reports range from 20 a day on the newest Flash to several hundred on Flash-Lite); Pro models are paid only; free-tier prompts may be used by Google. Groq: gpt-oss and Qwen models free at about 30 requests a minute and 1,000 a day, with a reported cut to 10 a minute and 100 a day from December 14. Because names and limits move this often, the code picks models from each provider's live list.
- **Built.** `toy/brain`: `json`, `understanding` (intent, facts, reaction, concern), `llm` (prompt, parser, `LlmChain` over Groq, Cloudflare, OpenRouter and Gemini with rest periods and a 6 s budget), `safety` (concern detection, reply and fact filters). The introduction scenario takes an `Understanding`, keeps recent exchanges as context, re-asks after off-topic chat with the model's reaction, and chats freely once done. `LocalBrainLink` runs the model on a worker thread and drops answers after stop. Simulator: WinHTTP / libcurl transport, secrets reader, `--llm`, `--llm-order`, `--secrets`. `*.local.ps1` is now git-ignored.
- **Tested.** 9 new LLM test groups with a fake HTTPS transport and clock (fallback, rate limits, daily quota, 404 re-pick, 400 retry, key routing, no keys in logs, safety filters, secrets parsing) plus the existing suites. Live on the owner's PC, Gemini `gemini-flash-lite-latest`, about 0.5–0.7 s a turn: the English introduction and a Russian one with "это я короче маша", "скоро шесть будет" → 5, "такой как небо" → blue, two off-topic turns answered kindly before the question was repeated, free talk after the introduction, "меня в садике дразнят" flagged as a concern, and "говори по-английски" switching language. Cloudflare was skipped as "key refused".
- **Seen and fixed.** Russian replies guessed the child's gender ("большая девочка") and the toy offered to sing; the prompt now forbids both. A concern was repeated on the next turn from context; concern now covers the current turn only.
- **Owner's first voice session.** "Меня зовут Андрюша" was heard and understood. At the name confirmation the child named the toy instead ("Давай будем называть тебя, красавчик"); the model read the toy's name correctly, but the rules then took "Давай" as a corrected child name. Fixed: once the model reports any fact, the rules do not guess others from the same words, and a toy name given during the name confirmation keeps the child's name and moves on to confirm the nickname.
- **Pending.** A Groq key (fastest, says it does not train on API data) and Workers AI permission on the Cloudflare token, so Gemini's free tier is the last resort; listening tests with real children's speech; a parent view of concern flags; the same contract in the house brain (P03).

## December 14, 2026 · the toy remembers what the child says

- **Asked.** The toy must analyse what the child says, store the important parts, and the simulator must let the owner check what is stored.
- **Built.** The LLM now also returns up to three new memories per turn (family, friends, pets, likes, dislikes, activities, plans, feelings, other), each one checked by `safety::cleanMemory`. The profile keeps them dated, de-duplicated and capped at 60 (`memory=` lines, profile version 2). The model sees the last 20 in free talk. A changed favourite updates the profile after the introduction. Concerns are kept as the child's words for a grown-up and never sent back to a model. Simulator: F3 memory view (concerns in red, PgUp/PgDn), `--show-memory`, `memories=N` in the headless summary, memories in the `llm` log line.
- **Tested.** New `memories` test group (model output limits and filters, de-duplication and upgrade, cap keeping concerns, round trip with `|` in text, dating, saving, concerns kept out of prompts, favourite change versus mention) and a `sim_show_memory` CTest. Live with Gemini on the owner's PC: a 14-turn Russian session stored "У Маши есть игрушечный динозавр Рекс, который рычит.", "…старший брат Петя.", "Завтра Маша с мамой пойдёт в зоопарк.", "Маша не любит кашу.", changed the favourite colour to purple, kept the bullying remark as a concern, and later answered "как там мой динозавр" with "Твой динозавр Рекс ждёт тебя…". An early run also stored copies of intro facts ("Любит котиков."); the prompt now forbids that.
- **Owner's report: "the toy doesn't remember anything".** The F3 view itself worked; nothing had been saved because the introduction never got past the name. In the owner's voice session the child named the toy ("Давай будем звать тебя Киса") at the name question and at the name confirmation; the model read it right but called it intent "no", so the toy dropped the name and asked "Как тебя зовут?" again, in a loop. Fixed: a toy name given early is kept and confirmed right after the child's name, a toy name at the confirmation is not a correction, the model is told the toy has no name until the child gives one, and F3 now also shows the step and anything heard but not yet confirmed. Replayed with the owner's words: name, nickname, age, colour, animal and two memories ("Есть сестра Аня.", "Рисует вместе с сестрой.") stored.
- **Owner's third session.** The introduction completed and was saved (Андрюша, Киса, pink, коты, one memory). "Мне сорок семь годиков" was stored as 7: the model gave no age for an out-of-range answer, and the rule parser read only "семь". The parser now reads tens ("сорок семь" = 47), so the toy asks again.
- **Pending.** A way for a parent to delete single memories; the parent's view on the house (P05); checking what children actually say over days, not one session.

## December 14, 2026 · jokes, games and talk after the introduction

- **Asked.** The simulator should hold a conversation, use and add remembered facts, tell jokes and play games, in Russian and English, with offline fallbacks.
- **Built.** `Companion` in the brain: built-in jokes (7 per language), riddles (10 per language, Russian folk ones), guess the number 1 to 10 and guess the animal from clues, with "ещё", "хватит", giving up and a re-ask on silence. The LLM now names the activity, judges game answers loosely and may write a joke; the game in progress goes into its context. Guesses never change the profile. The greeting recalls a remembered fact and offers games, as do the end of the introduction and offline free talk. Russian lines avoid the toy's gender ("У меня в голове число", not "я загадал").
- **Tested.** New `companion` test group (offline requests, riddle with hint and "ещё", number higher/lower, animal with LLM judging and a chat aside, LLM jokes, silence, the scenario greeting with a memory but not a concern, a guess not stored as a favourite, prompt and parser fields) and a `sim_games_ru` scripted CTest. Live with Gemini (Flash-Lite, about 0.5 to 0.8 s a turn): Russian and English sessions with jokes, riddles, number and animal games, a memory stored mid-game ("Went to the park with grandma.") and the toy going back to the game question after answering. Seen live and fixed: the model repeated the game as an activity on every guess, which restarted the game; it copied the example joke from the prompt; it added its own "want another?" after a joke.
- **Pending.** Model-written riddles with checked answers; word games (chains of words, "what rhymes"); a parent setting to turn games on or off; listening to real children play.

## December 14, 2026 · switchable Russian voices in the simulator

- **Asked.** Find several Russian voices and let the owner switch them in the simulator; later the parent app will choose the voice.
- **Built.** The voice is now a brain setting (`toy/brain/voices.hpp`: voice list with licence notes, the chosen id per language, saved as `brain.voice` in storage), so the parent app can set it over P01 later. The simulator registers what the PC can run: Supertonic 3 (10 speakers, Russian and English with one timbre), Piper Irina, Denis, Dmitri and Ruslan, and the Windows voices including the OneCore Irina and Pavel that the old System.Speech path could not see. `toy/tools/get-tts.ps1` downloads the neural ones (about 400 MB). In the window: V / Shift+V next / previous voice, F4 a list with licences; the toy says hello in the new voice and the choice is saved. CLI: `--voice <id>`, `--list-voices`, `--say TEXT` (audition one line into `--speaker-wav`). The mouth still follows the audio level, since every voice arrives as plain PCM.
- **Found.** sherpa-onnx 2.0 removed eSpeak NG, so Piper voices need phonemes from outside; the simulator loads `espeak-ng.dll` from Piper's Windows release and repeats piper-phonemize (clause punctuation kept). Supertonic pads each line with about 0.7 s of silence on both ends and talks slowly; the simulator trims silence for every voice and runs Supertonic at 1.15× speed.
- **Measured** on the owner's PC (first line, model load included; 16 kHz output): Piper about 1.0–1.8 s for 3–4.5 s of speech, Supertonic 1.3–1.8 s, Windows 0.35 s. Every voice's "Привет! Меня зовут Пушок. Сколько тебе лет?" and a longer line came back right through Parakeet, except "Пушок" heard as "Пушек" for Supertonic F1 and the Windows voices.
- **Licences.** Supertonic 3: weights OpenRAIL-M (use limits, commercial use allowed), code MIT. Piper Denis and Dmitri: data CC0; Irina: RHVoice data, licence unknown; Ruslan: CC BY-NC-SA 4.0 (non-commercial); all four were fine-tuned from the lessac voice, whose Blizzard 2013 data has its own terms. eSpeak NG is GPL-3 (used only to phonemize, in the simulator). Windows voices: this PC only. None of the neural voices is redistributed by the repository.
- **Owner's follow-ups.** `toy/tools/run-sim.ps1` starts the newest build with everything on (saved profile and memories, microphone, LLM keys from `setup-secrets.local.ps1`, the saved voice; `-Voice`, `-Lang`, `-Forget`). Russian log lines showed as `????` in Windows PowerShell: toy-sim now switches the console to UTF-8 while it runs and restores the old code page on exit, and reads its command line as UTF-8 (`--say "Привет"`).
- **Pending.** The owner's (and children's) ear: which voice the toy should have; Silero v5, Vosk-TTS and Kokoro-ru are not in sherpa-onnx and were left out; the P01 messages `voices.list` and `settings.set voice.*` in the contract.

## December 14, 2026 · a more cartoonish voice, adjustable in the simulator

- **Asked.** Make every voice a little more cartoonish (higher), and let the owner change it from the simulator.
- **Built.** A pitch setting in the brain next to the voice choice: `voice.pitch` in `brain.voice`, −4..+12 semitones, default +3. `VoiceBox` shifts whatever voice speaks (`toy/brain/voice_effects.cpp`: WSOLA stretch, then resample back), so Piper, Supertonic, Windows and babble all change the same way, and the line keeps its length so the mouth stays in time. In the window `[` / `]` move it one semitone and the toy says a line at the new pitch; the panel shows it next to the voice and F4 shows it too. CLI `--pitch N` (saved unless headless), `run-sim.ps1 -Pitch N`; `--say` and `--list-voices` print it.
- **Measured** on the owner's PC: "Привет! Меня зовут Пушок. Сколько тебе лет?" with Piper Irina, Supertonic F1 and Windows Pavel at 0, +3 and +6 all came back word for word through Parakeet (apart from the "Пушок"/"Пушук"/"Пушек" ending, which also happens at 0). The shift added about 20–30 ms per sentence. Unit tests check that a 200 Hz tone comes out at 400 Hz for +12, 238 Hz for +3 and 159 Hz for −4 with the same length.
- **Pending.** The owner's ear for the default (+3 is a guess); `voice.pitch` in the P01 `settings.set` contract.
- **Owner's follow-up.** The start command `toy\tools\run-sim.ps1` and its options (`-Voice`, `-Pitch`, `-Lang`, `-Forget`) now sit at the top of the repository README, with the window keys.

## December 14, 2026 · design: talking to the child's age, and learning from marks

- **Asked.** The owner suspects the toy does not talk to the child's age, and wants a way to mark inappropriate lines or jokes so later replies take them into account. Brainstorm only.
- **Found** on main `dcdc283`: age is asked, stored and passed to the model as a fact, but nothing uses it. The prompt is fixed at "children aged 3 to 10" and "a 4-year-old understands"; the safety filter, sentence caps, jokes, riddles and the 1–10 number game are the same for every age; the stored age never grows older. Toy lines can't be marked anywhere.
- **Proposed** in [ADR 0003](adr/0003-age-adaptation-and-feedback.md): an age-band table driving the prompt, content tags and a band-aware post-check, checked by an offline evaluation set rather than a per-turn judge; marks from the simulator (later the parent app) stored as `brain.feedback` notes and applied as prompt rules, better-line examples and a hard block on the marked line. Notes can only tighten the toy.
- **Decided.** Scope of a mark is split by reason: rude, scary, not-funny and wrong-fact marks cover the whole family; too hard or too easy covers that child only.
- **Decided.** Four age bands, 3–4, 5–6, 7–8 and 9–10+, then a fifth for two-year-olds on the owner's request. ADR 0003 accepted; the owner asked for both parts to be built.

## December 14, 2026 · the toy talks to the child's age, and learns from marks

- **Asked.** Add a band for two-year-olds and build both parts of ADR 0003; merge when ready.
- **Built.** Age bands 2, 3–4, 5–6, 7–8, 9–10+ (`toy/brain/age.hpp`) driving the prompt, a post-check on every model reply (`safety::fitToBand`) and the built-in jokes, riddles and games (number range 1–3 up to 1–100, fewer clues for older children, "who says moo?" riddles and mix-up jokes for the youngest, harder riddles from seven). The profile keeps the day the age was said and an optional pinned band. Grown-up marks (`toy/brain/feedback.hpp`): each reply carries its source, a mark stores reason, note and better line in `brain.feedback`, and marks feed the prompt, block the marked built-in item and drop a model reply that repeats the marked line. Simulator: X to mark, F6 to review, B and `--band` to pin a band, `mark` and `band` script lines, marks in `--show-memory`.
- **Tested.** Six new unit test groups (bands and ageing, the band post-check, the feedback book and its file, prompt contents, companion per band and with blocked items, the scenario end to end with marks) and a `sim_marks_ru` scripted CTest (a two-year-old gets numbers to three, a marked joke is stored for the family, a pinned 7–8 band gets numbers to twenty). Not yet tried against a live model.
- **Pending.** The introduction's scripted lines are the same for every band; an evaluation set against a live model per band; summarised rules once a family has many marks; P01 messages for marks and the band.

## December 14, 2026 · analysis: running the simulator from Cloudflare

- **Asked.** Find ways to run the simulator from Cloudflare hosting so more people can try the toy, comment on it and adjust its behaviour. Analysis only.
- **Found.** The core and brain are portable C++17 and compile to WebAssembly; the SDL2 window has an Emscripten port. Three things cannot go to a browser as they are: the LLM keys, the ~520 MB Parakeet recogniser and the 25–90 MB neural voices (static files on Workers are capped at 25 MiB each). The brain's `HttpClient` is synchronous on a background thread, so a web build needs pthreads (COOP/COEP headers) or Asyncify. Workers AI has Whisper (46.6 neurons per audio minute, zero data retention) but no Russian text-to-speech. Reviewers can only tune what is data, so prompt sections, the age-band table, jokes and riddles and extra blocked words should move into a versioned behaviour pack.
- **Proposed** in [ADR 0004](adr/0004-hosted-simulator.md): option A, the toy and brain in the browser with a thin TypeScript Worker for the key proxy, D1 marks (ADR 0003) and behaviour packs, behind Cloudflare Access for invited grown-ups; move the brain to a Durable Object behind P01 (option B) once P01 exists. Rejected for now: streaming the native sim from a Container (paid, laggy audio, nothing carries over) and a review-only site (testers would need to install the Windows build).
- **Decided.** Option A. ADR 0004 accepted.
- **Pending.** Who gets access, whether to add Whisper on Workers AI, the domain, and the go-ahead to build.

## December 14, 2026 · the simulator on Cloudflare, each reviewer with their own toy

- **Asked.** Merge ADR 0004, build option A, adjust the workflows, deploy, and give each user their own memory online.
- **Built.** A WebAssembly build of the core, brain and bridge (`toy/backends/web`) and a Cloudflare Worker with the page (`web/`). Reviewers sign in with a name and a shared passcode; their toy's profile, memories, voice setting and marks are saved in D1 under that name and come back on any device. The Worker proxies LLM calls (Workers AI through its binding needs no key; Groq, Gemini and OpenRouter keys are optional secrets) and caps 400 calls per reviewer per day. Hold to talk uses the browser's speech recognition; typing always works; the browser's voice speaks the toy's lines. "Mark" on the toy's latest line saves an ADR 0003 mark, and the panel lists everyone's marks. `.github/workflows/web.yml` builds on pull requests and deploys on pushes to `main`.
- **Tested** locally with `wrangler dev` and Playwright: the Russian introduction by typing, a mark saved and listed, the same reviewer's toy greeting them by name after a reload, and a second reviewer getting a fresh toy.
- **Not yet.** Behaviour packs (ADR 0004 step 1), Cloudflare Access instead of the passcode, and a neural voice in the browser.

## December 14, 2026 · a plush face that shows the toy's mood

- **Asked.** Make the simulator's character nicer, try the available design skills and 3D libraries, and make the face follow speech and emotions.
- **Looked at** LVGL 9 + ThorVG (SVG/Lottie), Rive, raylib/sokol and a mesh rasteriser ([face rendering](research/face-rendering.md)). Decided: a portable analytic renderer in the core, behind a new `FaceRenderer` interface. GPU and Rive faces stay an option for a Pi backend; Lottie stays an option if a designer draws the character.
- **Built.** The plush face: a lit furry ball, glossy eyes with lids and lashes, brows, cheeks, nose, and a mouth with tongue and teeth. Eight moods (`BrainReply.mood`), chosen by the LLM's new `"mood"` field or by `brain::guessMood`. The mouth now also shows the teeth on hissing sounds. Simulator: `--face`, G, F7, `--face-gallery`. A design-critique pass darkened the brows, thickened the lips, made the surprised "o" and the curious brow bigger, and moved the age candles above the brows.
- **Measured** on the owner's PC: 1.1 ms per 240×240 frame. Unit tests: moods reach the face and fade 3.5 s after the line; every mood draws differently; the face eases between moods; unknown LLM moods are dropped.
- **Pending.** Frame time on the XIAO ESP32S3; the owner's taste in fur colour and eye size; `mood` in the P01 contract text.

## December 14, 2026 · one script to set up the simulator's deploy

- **Asked.** A script that signs in to Cloudflare and gets and sets the deploy secrets itself, because the first deploy stopped on missing secrets.
- **Built.** `web/setup-cloudflare.ps1` (PowerShell 5.1 and 7): GitHub and Cloudflare sign-ins in the browser, the account from the sign-in, a deploy token from Cloudflare's pre-filled token page (Cloudflare lets no script create tokens, so the owner presses Create and pastes it), a generated passcode, the repository secrets set with `gh secret set`, then the `web` workflow started and followed to the link. Values are saved in `setup-secrets.local.ps1`; tokens are never printed.
- **Tested** here: the script parses in PowerShell 7.4, and reading and writing `setup-secrets.local.ps1` lines keeps their `$env:` style and placeholders. Not yet run on Windows against the real accounts.
- **First run on the owner's PC** stopped at the Cloudflare sign-in: Node.js 23.7 has no zstd in `node:zlib`, which wrangler's undici needs (wrangler 4 asks for Node 22.19+). The script now checks Node first and offers to install the current LTS with winget; `web/package.json` states `engines.node >=22.19.0`.

## December 15, 2026 · a language switch on the online simulator

- **Asked.** A visible way to switch the online simulator to English.
- **Built.** RU and EN buttons next to Start over. They ask the toy the way a child would ("speak English", "говори по-русски"), so the brain answers, keeps the current question and saves the language in that reviewer's profile; the active button follows the toy's language, also when it switches because the child spoke the other language. `?lang=en` still picks English for a brand-new toy.
- **Tested** with `wrangler dev` and Playwright: EN switched the toy ("Okay, I'll speak English. What's your name?"), it greeted in English after a reload, and RU switched back.

## December 14, 2026 · reviewer comments carry context, and a daily session analyses them

- **Asked.** A separate session that checks the online simulator every day, downloads new reviewer comments with the state, picture, log and the questionable worker or LLM request and response, analyses them, and writes readable reports that confirm or reject each problem, explain its likely cause and list ways to fix it.
- **Built.** A D1 `comments` table and `POST /api/comments`: every mark and every new "Comment or report a problem" saves the toy's status, the deployed commit, the face (JPEG) at the line and at the comment, the last 120 conversation and diagnostic lines, and the last 8 LLM requests and responses (`toy_llm_trace()` in the WebAssembly). `GET /api/comments/export` gives new comments to a bearer token. [docs/feedback-reports](feedback-reports/README.md) holds the analysis procedure, a cursor and the daily reports; a scheduled session runs it every day and opens a report pull request.
- **Tested** locally with `wrangler dev` and Playwright, with the LLM answered by a stub: a mark and a comment were saved with state, log, one LLM exchange (system prompt included) and two ~19 KB faces; the export pages by id and refuses a wrong token. The live site's D1 was read through the Cloudflare connector (tables `blobs`, `usage`; no comments yet).
- **Pending.** The table appears on the live site with the next deploy of `main`. Reports are public in this repository, so they name reviewers R1, R2… and leave out children's names.

## December 17, 2026 · mark any of the toy's lines, and general comments

- **Asked.** Why only the latest line can be commented on or marked in the online simulator; let any line be marked, and add a way to comment on nothing in particular.
- **Why it was so.** The bridge kept only the toy's last line (`lastSaid`) for a mark, and the page removed the Mark button from older lines; the comment form always attached the last line too.
- **Built.** The bridge keeps the toy's last 64 lines with an id, source, age band and the child who heard them (lines before the child gave a name get it once known). Each toy line on the page has Mark and Comment; marks go through `toy_mark_line(id, …)`, so the scope follows the reason as in ADR 0003 for any line. "General comment or problem" saves a comment about no line (`kind = general`). Every row says which line it is about in `state.about` (id, time, band, how many lines ago, latest or not); the daily analysis procedure reads it. No database migration.
- **Tested.** Unit test of the line history through the core (ids, child filled in, an early line marked "too hard" goes to that child). `wrangler dev` with Playwright: an older line marked "too hard for Маша", the greeting marked "scary for the family", a comment on an older line and a general comment, all exported with the right line, source, face and `state.about`. Also fixed the page's `.toy` style leaking onto toy lines in the conversation.
- **Then asked.** Make sure the daily check covers every new comment and mark.
- **Built.** The procedure now counts the new rows and must analyse all of them (every id gets a table row, duplicates included, and the report ends its summary with a coverage line), never moves the cursor past an unanalysed row, and treats a closed, unmerged report PR as not done. Marks are cross-checked against the reviewers' toy memory (`blobs.brain.feedback`, newer than the cursor's new `marks_checked_at`), so a mark whose context failed to save is still analysed, as a "mark without context"; this replaces the one-time backfill flag. The page also retries saving a mark's context once and says so if it fails.

## December 17, 2026 · brainstorm: singing with the child

- **Asked.** How the toy could sing with a child: karaoke-style singing along, which models it needs, how to organise it and prepare songs, and a "Shazam" mode where the child sings a tune or words and the toy finds the song and joins in. Design only.
- **Found.** Today's toy audio is half-duplex, so the first mode that fits the hardware is the karaoke-gap game already planned for age 3 (the toy sings, the child fills the word or line). Singing together needs a play position, capture timestamps, a full-duplex flag and echo cancellation in the HAL. Songs should be prepared offline as packs; only pitch tracking (SwiftF0, MIT, about 96 k parameters; or YIN on the ESP32), the existing recogniser and small matching code run live. Recognising a child's humming is not a fingerprint (Shazam) problem: with our own catalogue, lyric n-grams plus key- and tempo-free melody matching are enough. Singing voice options: DiffSinger via OpenUtau (Apache-2.0/MIT, voicebank terms vary), the toy's TTS voice pitched onto the melody, or a recorded performer. Licensing: folk and old public-domain songs and songs written for the toy are safe; most Soviet cartoon songs are still protected, and the words of «В лесу родилась ёлочка» probably are in Russia until 2034.
- **Proposed** in [sing-along research](research/sing-along.md): a five-phase plan from gap songs in the simulator to "guess my song" and singing together, P01 song messages, and no singing audio kept or sent to third parties by default.
- **Pending.** The owner's choices on the singing voice, catalogue policy, together mode on the XIAO versus a Linux board, and the family songbook.

## Shared 3D trunk companions
Added three procedural 3D character shapes and six material options, a hollow flexible trunk, animated eyes and mouth, live state, rotation and persistent appearance selectors for both desktop and hosted simulator. Shared simulator-only C++ renderer with SDL geometry and WASM Canvas projection; retained the original display and previous browser characters. Added geometry tests over 216 combinations; CI and hardware visual/performance verification pending. Detailed sculpted textures, true skeletal GLB assets and native companion screenshots are future refinements.

## December 20, 2026 · plan: the round-screen ESP32 as the simulator's front end

- **Asked.** Use the existing ESP32 round-screen board (maybe inside a minion-like toy with mechanical parts) as the front side of the simulator on the laptop, with voice both ways: a minion-eye character that can also show system information and text, a connection to the laptop, audio protocols, Wi-Fi. Plan it and start building in several threads.
- **Proposed.** [ADR 0005](adr/0005-device-front-end.md): the board is a thin front end; the core and the brain stay in `toy-sim`, and the device draws the face itself from parameters with the same `toy/core` renderers. [Front link v1](protocols/front-link-v1.md) with a JSON schema and two fixture sessions in `contracts/`: WebSocket with the laptop as server, UDP discovery, Improv Wi-Fi provisioning over USB, 16 kHz PCM in 20 ms frames, pacing and `speaker_status`, `eye`/`scene`/`caption`/`sysinfo`, inputs from touch, BOOT and the IMU, named motors, a pairing token. The wire shape was agreed with the laptop-bridge and firmware threads before writing it down.
- **Pending.** The owner's choice on the ADR; which mechanical parts the minion toy has; a speaker for the board's MX1.25 connector; whether the board's current firmware must be kept (flashing replaces it). Nothing measured yet; latency targets are in the spec §5.

## December 20, 2026 · the goggle eye character for the minion-style front device

- **Asked.** As part of the next step, the existing ESP32 round display, mounted in a minion-style plush, becomes the front of the laptop simulator. It needs a new character: one minion-style eye that blinks, looks around, shows emotions and reacts to speech, and can also show system information and text. It should be selectable in the simulator, portable to the ESP32, and an original look. The owner sent a photo of the toy: a grey goggle ring, a brown iris, a black pupil, a white highlight and a yellow lower lid.
- **Built.** `GoggleEyeRenderer` in the core (`FaceStyle::Eye`, `--face eye`; `minion` is also accepted). It draws all eight moods and every core expression, saccades, sound-driven pupil and iris glow (new `EyePose::hearLevel` from the mic), and info and text panels inside the pupil (`FacePanel` in `EyePose`; `ToyCore::showPanel`, `showText`, `showPage`, `setInfoLines`; `CoreStatus::panel`). It also has a half-resolution mode (`CoreConfig::eyeRenderScale`). Simulator: **G** cycles plush, classic and eye; **I** cycles the panels; scripts accept `face`, `panel` and `text`; the summary line shows `face=` and `panel=`; `--face eye --face-gallery` writes the [eye gallery](research/face/gallery-eye.png) ([rectangular panel](research/face/gallery-eye-st7789.png)). The front-link spec (PR 32) maps its eye, sysinfo and text messages onto these calls.
- **Tested.** Unit test `goggle eye`: pupil dark and white light at rest, a blink shows the yellow lid, every mood differs from neutral, the info panel shows text in the pupil, half resolution fills 466x466, and through the core a text panel shows, a page times out and a squeeze returns to the eye. Headless test `sim_headless_eye` runs face, info, text and a turn. All 16 ctest tests pass on Linux (GCC). The SDL window build was checked on Linux, not on the owner's Windows PC.
- **Measured.** On the cloud build machine (not the ESP32), a frame takes 1.3 ms at 240x240 and 4.6 ms at 466x466, and 1.6 ms at 466x466 with scale 2.
- **Pending.** Frame time on the ESP32-S3 at 466x466 (target 20 fps or better, with scale 2). The hosted web simulator does not offer the eye yet. Other faces ignore the panels.

## December 20, 2026 · simulator device mode: the laptop side of the front link

- **Asked.** As part of the ESP32 front-end plan: a mode in `toy-sim` that accepts the round-screen device over Wi-Fi, advertises itself, takes the device's microphone into speech recognition, sends the toy's voice and face back, shows the link status, and a fake device to test it without hardware.
- **Built.** `toy-sim --device` (window or headless) with a WebSocket server on `ws://<laptop>:8765/v1/device`, a UDP beacon and probe answer on 47800, an optional pairing token, and a link panel in the window (address while waiting; device, IP, round-trip time, RSSI and frames once attached). A `DevicePump` moves device audio and inputs into the simulated board and the speaker, face, scene, caption and servo out, so the core and brain run unchanged. New portable `toy/link` library for both ends; `toy-fake-device` CLI. Wire format as in [front link v1](protocols/front-link-v1.md), agreed with the protocol and firmware threads.
- **Tested** on Linux (Ubuntu 24.04, GCC, warnings as errors): `toy_device_link_tests` (WebSocket accept key and SHA-1 vectors, frame round trips up to 70 KB masked and unmasked, fragmentation, the audio header, hello parsing, bad token and wrong version refused, discovery over loopback, and a full parrot turn through the pump: 1 s of tone up, the same audio back with first/last flags, faces listening then talking, battery and RSSI applied, panel resized to 466×466 and back) and `sim_device_fake` (two processes, two turns: 37 760 mic samples in, 37 760 speaker samples out). The window build with SDL2 compiles; the window itself and Windows were not run here.
- **Pending.** Andrey's Windows run (firewall prompt for private networks), a real device, latency against the spec's targets, and the `text`, `led` and `look` messages.

## December 20, 2026 · ESP32 front-end firmware for the round AMOLED board

- **Asked.** Use the existing ESP32 round-screen board, maybe inside the minion toy behind its goggle, as the front end of the simulator on the laptop: Wi-Fi, finding and connecting to the simulator, audio both ways, display commands, inputs.
- **Built.** `toy/front`, the device side of front link v1 in portable C++17 (session, speaker playout buffer, screen composer with local blinks, glances and mouth from the audio playing, touch gestures, Improv Wi-Fi serial, laptop discovery), and `toy/backends/esp32`, an ESP-IDF 5.5 firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75 around it (display, both codecs at 16 kHz full duplex, touch, BOOT key, Wi-Fi with three stored networks, USB provisioning, UDP discovery, WebSocket link with backoff, optional servo). `toy/tools/provision-front.py` sends the Wi-Fi network, laptop address and token over USB. `toy-front-host` runs the same logic on the laptop against `toy-sim --device`. Firmware version 0.1.0.
- **Tested.** 16 unit tests of `toy/front` pass on Linux. The firmware compiles with ESP-IDF 5.5.7 for the ESP32-S3 with no warnings in its own code (1.2 MB of a 4 MB app slot); the registry was not reachable here, so the drivers were taken from their GitHub sources for that build, and CI now builds it with the registry. With the laptop side's branch merged locally, `toy-front-host` against `toy-sim --device --brain parrot` took two squeeze turns: 38,400 mic samples up, 38,400 reply samples played, 21 face messages, no underruns, no unparsed messages. The Improv frames of the Python tool and the firmware match byte for byte.
- **Not tested.** Nothing has run on the board yet. To check there: panel byte order and colours, frame time at 466×466 (target about 20 fps), mic gain and speaker volume, touch, the latency table in the spec, Wi-Fi reconnects. Not implemented: battery reading, IMU gestures, the PWR key, servo ramps, mDNS, SoftAP. The minion eye renderer is added as a face style when its thread puts it in `toy/core`.
- **First board run.** The board's whole 16 MB flash was read twice to a backup outside the repo (matching SHA256) before anything was written. The CI build was flashed and verified, Wi-Fi was set up over USB with Improv from a local file that stays out of git (`*.local.*` is now ignored), and the board found the laptop by itself and linked to `toy-sim --device`. Found and fixed: the firmware sent the chip's own temperature (about 50 °C) as the toy's temperature, so the brain sent the toy to rest as too hot; `front info` got no answer right after an Improv frame. Still to check on the board: colours, frame time, touch, mic and speaker levels, latency.
- **On the board, after the fix.** Andrey's photo shows the goggle eye with the right colours (yellow lids, white eyeball, orange iris), so the panel's byte order (`kSwapBytes`) is right. The toy linked again with no too-hot rest; Wi-Fi signal was weak (-77 dBm). A long caption was cut after three lines ("Привет! Я твоя новая игрушка. У..."), so captions now page through three lines at a time, 2.5 s a page, and keep the last page.
- **Voice on the laptop until the board's speaker arrives.** Andrey asked about a Bluetooth speaker. The ESP32-S3 has only Bluetooth LE, with no Classic audio (A2DP), so a Bluetooth speaker pairs with the PC instead. `toy-sim --device --laptop-speaker` keeps the toy's voice on the PC's sound output while the board still listens, shows the eye and takes touches. Tested by the new `sim_device_laptop_speaker` ctest (mic audio comes up, no speaker audio goes down, the PC plays the reply).
- **First voice test on the board.** Speech went board mic → laptop recogniser (Russian, accurate) → reply, about 0.2 s after release and 0.2 s more to the reply. Andrey asked that the laptop playback simulate the real path, so `--laptop-speaker` now still streams the voice to the board, and the PC plays each sample when the board's playout clock (its `speaker_status`) says it played it: the board's buffering, the network and the 60 ms prebuffer all show up as latency. The link dropped a few times on weak Wi-Fi (-77 dBm, "no word for 6 s"): the firmware now keeps texts whose send timed out and retries them (a pong above all; `front info` shows `send_retries`), and the laptop waits 10 s instead of 6 s before dropping a quiet device (spec updated). Found but handed to another thread: the intro script mixes up "меня зовут" and "тебя зовут".
- **Link model: interrupts are not underruns.** The model counted an underrun each time a reply was stopped; a gap now counts only when more of the reply arrives after it (found on Andrey's PC).
- **The laptop speaker sounds like the board would.** Andrey wanted the PC speaker to go through the streaming as well, with its delay. With `--laptop-speaker` the voice is now framed and paced exactly as for the board (20 ms frames, 300 ms lead), then crosses a simulated Wi-Fi link (`LinkSim`: 40 ms one-way delay, 0 to 20 ms jitter per frame, about two TCP retransmit stalls of 120 to 300 ms a minute, in order) into a device-like speaker buffer (60 ms prebuffer, re-prebuffer after an underrun), and the PC plays what comes out. A stop also arrives late, so the toy talks on for the link's delay as the board would. After each reply toy-sim logs `sim link: reply 1.2 s, first sound after 234 ms, underruns 0, buffer max 365 ms`. `--link-latency`, `--link-jitter` and `--link-stalls` change the link; `--no-link-sim` plays straight from the toy as before. Tested by four `device_link` cases (delay, underrun and prebuffer, late stop, stalls keep order) and the `sim_device_laptop_speaker` ctest, which now needs the link report. Andrey chose (decision card) to combine the two: while the board is linked the PC follows the board's real playout clock, and the model is the fallback when no board is linked. Building that turned up a stall in the speaker pacing: a reply tail shorter than one 20 ms frame waited for more audio while the core waited for the speaker to empty; a part frame now goes out after 60 ms.

## December 20, 2026 · voice drop-down, voice studio with favourites, and a key list in the simulator

- **Asked.** Shift+V for a drop-down of voices; Ctrl+V for a page with the model's details, a pitch slider, a model drop-down, a name field and a Save button that records the voice and pitch as a favourite, and browsing saved favourites to make one current; ? for all keyboard shortcuts with descriptions.
- **Built.** In `toy/brain/voices.hpp`: `VoiceInfo::model`, `VoiceFavourite` with its text form, and `VoiceBox::favourite` / `apply`. The simulator stores favourites under `brain.voice.favourites` and the window gets the Shift+V drop-down, the Ctrl+V voice studio (keyboard with Tab between fields, or the mouse; the slider drags) and a ? / F1 shortcut page. Shift+V used to step back through the voices; the list replaces that.
- **Tested.** New `testFavourites` unit test (text round trip, bad lines skipped, pitch clamped, capture and apply, a favourite whose voices are gone only sets the pitch); all 15 ctest tests pass on Linux. Drove the window under Xvfb with synthetic keys: the drop-down, the studio and the key page render, a favourite saved from the studio is written to storage and applies.

## December 20, 2026 · the minion plush body

- **Asked.** Whether the repository has specs for this minion toy. It had none: only the eye's colours from the owner's photo.
- **Found.** From the owner's photos and answers: Thinkway Toys Stuart plush (labels PA-18832 and 09T-01334713 name the maker and filling, not the model; closest match Talking Tumbling Stuart, item 20194), battery boxes in the legs, goggle ring about 79 mm outside and 51 mm inside. Written up in [minion body notes](research/minion-body.md).
- **Pending.** Switch it on to see what moves; battery voltage; any built-in speaker; the board's outline in millimetres before opening the goggle.

## December 20, 2026 · the introduction tells "меня зовут" from "тебя зовут"

- **Asked.** Andrey's voice test on the board, offline intro: "меня зовут Андрюша, а тебя зовут Киса" saved the child as Киса and offered Андрюша as the toy's name, and "Ку-ку" was accepted as a name. Andrey then asked for the introduction to understand "меня зовут..." and "тебя зовут..." better and to accept different ways to confirm names, age and so on.
- **Cause.** `parseName` and `parseNickname` took the words after whichever lead-in phrase ended last in the answer, with no idea whose name it was, so the second "зовут" won; nothing refused interjections.
- **Built.** Names now carry an owner (child, toy, or whoever was asked), end at "а / и / and / but" or a yes/no, and interjections, greetings, question words and verbs said to the toy ("слышишь") are refused. `parseNameClaims` gives the names said with an explicit owner; the scenario keeps the toy's name said alongside the child's, offline too, and "меня зовут ..." corrects a wrong child's name at any later step.
- **Merged with the PC session's version.** A session on Andrey's PC fixed the same bug in parallel (commit 7c4e2ce on `claude/project-thread-fl5dhz`, tests from the board's transcript). Its scenario changes (`parseNameClaims`, corrections after the name is settled, toy name kept during confirmation), its later commit 716834f (more ways to start over: "давай познакомимся заново", "давай снова познакомимся", "забудь всё", "forget everything"; a name ends at "всё так") and all its brain tests are folded in here so only one version lands; that branch's simulated-link change is separate. More ways to say yes or no, and ages like "скоро шесть" (5), "пятый год" (4), "шести". Details in the architecture handoff, revision 27.
- **Tested.** New `whose name`, `names with their owners`, `scenario both names` and `scenario: names both ways, corrections` tests (Russian and English, both orders, the board's exact sentence, "Ку-ку" asked again, the child's own name refused as the toy's) and more yes/no and age checks. Andrey asked to check starting the introduction over: the new `scenario restart` test runs a whole introduction, then "давай заново" / "start over", a fresh scenario on the same storage (the toy switched off and on) and a restart half way, and checks that no old name comes back, including a toy's name heard in passing. All 21 ctest tests pass on Linux. Not yet tried on the board.

## December 20, 2026 · models and voices for a fresh clone

- **Asked.** Andrey asked whether the voice models and voices exist only on his PC, and for instructions or a script to download them.
- **Found.** None of them are in git: `.toy-sim/` is ignored, and every model already comes from `toy/tools/get-stt` and `get-tts` (pinned sherpa-onnx v2.0.4 and Piper 2023.11.14-2 releases on GitHub). The PC's `.toy-sim/stt` (664 MB) and `.toy-sim/tts` (398 MB) hold exactly what those scripts fetch, nothing added by hand. The Windows voices come with Windows. The rest of `.toy-sim` (profile, reviewer marks, chosen voice, favourites) is the PC's own state, not models.
- **Built.** `toy/tools/get-models.ps1` and `get-models.sh`: one command that runs both downloads and then lists what is present, including the Windows Russian voices (with how to add them) or, on Linux, libespeak-ng and espeak-ng; `-Check` / `--check` only lists and exits 1 if something is missing. The READMEs now say that models are not in git and point to the one command.
- **Tested.** `get-models.sh --check` on Linux in an empty clone lists every item as missing and exits 1. `get-models.ps1 -Check` parses and runs under PowerShell 7 on Linux with the same result; it has not been run on Windows yet, so the Windows voice lookup is untested.

## December 20, 2026 · the board chooses among simulators

- **Asked.** Andrey: local simulators on Mac and Windows should broadcast their status and address while running; the ESP32 should show which simulators are available and let him choose where to connect; history, facts and other details stay on the simulator side, the board being a remote microphone and display.
- **Built.** The beacon now carries `os`, `state`, `busy`, `device`, `toy`, `lang` and `uptime_s`, sent by every simulator window (`--no-device` to stop it), with a fallback port when another simulator on the same machine holds 8765 or 47800. On the board: a list of simulators heard in the last 5 s, an automatic choice when only one fits (the stored one, the only one, or the only free one), and otherwise a touch picker; holding BOOT for 2 s opens it any time. A tap stores the choice and relinks straight away. `front sims` and `front sim <name>|-` over USB. Firmware 0.2.0. Spec §3 says what is kept where: the board holds only how to reach a simulator.
- **CI.** New macOS job builds the simulator and runs every test on Apple silicon.
- **Tested.** New `testSimPicker` (beacon status, list, expiry, automatic choice, picker drawing and hit tests) and `testBeaconStatus`; all 22 ctest tests pass on Linux; the firmware builds with ESP-IDF 5.5.
- **Pending.** Try the picker on the board with two simulators (Windows and Mac).

## December 20, 2026 · desktop marks to the online database

- **Asked.** Andrey: check whether local simulators keep comments and send them to the database; then do both options (a one-time export of saved marks, and live upload).
- **Found.** Live upload already exists since PR 45: each new mark in the native simulator goes to D1 `comments` (user `toy-sim-local`) through the D1 REST API, with credentials in `cloud-secrets.local.env`. Marks saved before that, or made with it off, stayed only in `.toy-sim/brain.feedback.bin`. Desktop sims have marks only, no free-text comments.
- **Built.** `toy-sim --export-marks`: sends the saved marks once (`state.exported: true`, no conversation), with a uid hashed from each note and an insert that also skips a line already marked for the same reason by the same user, so it is safe to repeat and does not duplicate live-sent marks.
- **Tested.** New `testExportedMark` in `cloud_marks_tests`; all 25 ctest tests pass on Linux. The export ran headless against a marked storage folder and reported the missing HTTPS/credentials correctly; it has not been run against Cloudflare from here (the cloud session cannot reach the API).
- **Pending.** Andrey runs `toy-sim --export-marks` on the Windows PC (and the Mac) once `cloud-secrets.local.env` is in place.

## December 20, 2026 · games and conversation topics for each age band

- **Asked.** Andrey asked to suggest and plan other games and conversation topics for each age band (singing and the introduction are separate threads).
- **Found.** The toy has three games (riddles, guess the number, guess the animal) and jokes; the band already sets the number range, clue count and which items fit. Research on preschoolers and voice agents: children repair failed turns by repeating and getting louder and should never be blamed for a recognition failure (Cheng et al. 2018); a voice agent asking questions during a story matched a human reader for 3–6-year-olds (Xu et al. 2022); Russian kindergarten word games give familiar one-word-answer games.
- **Planned.** [Games and topics research](research/games-and-topics.md): about 25 games on eight reusable engines, a starter set and round length per band, topics and question starters per band in Russian and English, a code shape (`GameDef` in `Companion`) and five phases. Architecture handoff revision 31.
- **Pending.** Andrey's answers to the five questions at the end of that document; building waits for his go-ahead.

## December 20, 2026 · singing games research

- **Asked.** Andrey asked for research on options for singing games (singing along, karaoke and the like), building on the sing-along design (PR 24).
- **Found.** Fifteen formats fit the toy; most of the value needs no pitch tracking: lullaby, finish the line, echo song, name and birthday song, silly swap, sing it like a mouse, freeze the music, clap back and "guess the toy's tune" (the toy hums, the child names it) all run on today's half-duplex hardware. Early-childhood guidance names the same activities for ages 1 to 4. New singing synthesiser SoulX-Singer (Apache-2.0, February 2026) covers Mandarin, English and Cantonese only, so DiffSinger stays the route for Russian.
- **Written.** [Singing games](research/singing-games.md): games per age band, three tiers by hardware, new parts (note synth, clap detector, sung slots from the TTS voice, `Activity::Sing`), where each game runs, a revised build order and four new owner decisions. Architecture handoff revision 32. Nothing built; documentation only, so no module version changes.

## December 20, 2026 · the introduction and loose wording (analysis)

- **Asked.** Andrey: the introduction seems too strict and easily thrown by unusual sentences; use an external large LLM (Gemini for now, maybe a small local model later) when the reply is not clear. Analysis first.
- **Found.** The LLM chain (Groq, Cloudflare, OpenRouter, Gemini) already exists but is asked about every turn when keys are present; with no keys or network the rules decide alone. A probe of 110 Russian and English answers through the offline rules: about 30 wrong answers taken as fact and about 20 good answers refused. The rules have no notion of being unsure, so a confident wrong answer would also slip past an "ask the LLM when unclear" gate. Full table and causes in [ADR 0006](adr/0006-introduction-understanding.md).
- **Proposed.** ADR 0006 option A: parsers return Sure / Guess / None; the introduction calls the LLM only on Guess or None (free talk keeps calling it every turn); offline guesses become one clarifying question; plus rule fixes (non-answers, stop words, negation, Russian case endings, school grade to age, more colours and toy-name phrases) and a prompt change (names in base form).
- **Decided.** Andrey chose option A (rules first, LLM when unsure). The open questions were settled by defaults: the toy offers its own name from a built-in list, and "не скажу" is asked again gently.
- **Built.** `Certainty` and `IntroductionScenario::certainty` / `wantsUnderstanding`. `LocalBrainLink` skips the model for Sure intro turns and logs `llm: (not asked: the rules are sure)`. Fixed the rules for the probe's cases (noise words, instrumental names, anchored age, "will be", negated colours, colour-like things, `parseAnimal`). Offline answers for questions back, refusals, needs, "придумай сам" and a rainbow. The prompt asks for base-form names and treats refusals and needs as non-facts.
- **Tested.** New `loose wording (ADR 0006)` group (48 probe cases with expected facts and certainty, the rule pieces, the gate) and the updated link tests. All 25 ctest suites pass on Linux (sim scripted intros included).
- **Pending.** Measuring how many real intro turns still go to the model, on the hosted simulator and the PC.

## December 20, 2026 · first word games and topics per band

- **Asked.** Andrey: merge the games plan and carry on implementing it without supervision.
- **Decided (defaults for the plan's open questions, see §9 there).** Phase 1 word games first; movement games stay planned for phase 5 with the song player; no scores or "wrong" up to 6; quiz facts only from a checked list; content drafted here for Andrey to review.
- **Built.** Eight word games on one generic flow in `Companion` (yes/no, finish the rhyme, transform a word, name the colour on the screen), Russian and English content written separately, band-aware offers, new LLM activities, and a topics line per band in the prompt. Architecture handoff revision 34.
- **Tested.** New `word games` test in `llm_tests` (offline requests, every game's content, rounds per band, kind lines for the young, hints from 5, the model's judgement, free talk mid-game, the colour on the screen, Russian-only game in English, marked items, offers by band, prompt topics); `sim_games_ru` now also plays «съедобное — несъедобное». All 25 ctest tests pass on Linux (headless build, warnings as errors). Not yet heard on the board.
- **Pending.** Andrey reviews the content lists; phase 2 (stories, would you rather, what if, pretend play).

## December 20, 2026 · stories, pretend play and open questions

- **Asked.** Andrey: continue implementing the games plan without supervision.
- **Built.** Phase 2: stories with questions (three folk tales per language retold in our own words, happy endings), pretend play (doctor, shop, space), «что лучше» / would you rather, «что было бы, если» / what if, and «сочиним сказку» / story builder, on three new engines in `Companion`. The model's reaction to the child is used when there is one; fixed lines offline. Architecture handoff revision 35.
- **Tested.** New `talk games` test in `llm_tests` (requests, every step welcomed, the model's reaction used, the ending and "ещё сказку?", "why?" only from seven, what if not offered under seven, the builder with and without the model, prompt guidance). All 25 ctest tests pass on Linux.
- **Pending.** Andrey reviews the stories and questions; phase 3 (word chain, name three, picnic list, cities, hidden rule, twenty questions).

## December 20, 2026 · word chains, cities, name three and the picnic list

- **Asked.** Andrey: continue implementing the games plan without supervision.
- **Built.** Phase 3: the animal word chain, «Города» / cities, «назови три» / name three and «я беру в поход» / I'm going on a picnic, on three new engines with Russian and English content. Twenty questions and the hidden-rule game are deferred: offline the toy cannot answer the child's free questions. Architecture handoff revision 36.
- **Tested.** New `list games` test in `llm_tests` (requests, the chain's letter and repeats, "не знаю" in the chain, cities in English, name three with partial answers and word forms, the picnic list with a forgotten thing and its end at 5–6, offers by band, prompt rule). All 25 ctest tests pass on Linux.
- **Pending.** Andrey reviews the word lists; phase 4 (quiz from checked facts, maths, first sound, spelling, odd one out).

## December 20, 2026 · parent app, first version

- Built the first parent app on the hosted simulator ([ADR 0008](adr/0008-parent-app.md), architecture handoff revision 37): `/parent/` edits the signed-in toy's child profile (name, toy's nickname, birthday, age, band, language), topics to avoid, memories (concerns first, Forget), marks (switch off, delete) and shows the grown-up's own history. The brain gained a birthday (the age follows it; the introduction skips the age question) and a topics-to-avoid prompt section that survives "start over".
- Defaults chosen without the owner, all listed in the ADR: one child per toy, same sign-in, English only, conflicts merged by re-applying the grown-up's edits to the toy's newest version, no transcripts, made-up data only on the hosted simulator.
- Tested: `ctest` on the cloud build machine (25 of 25, `-DTOY_SIM_WINDOW=OFF -DTOY_SIM_TINYVOCA=OFF`), `npm test` in `web/` (11 of 11), `tsc --noEmit`, and a Playwright run against `wrangler dev` with local D1 at phone size: sign-in redirect, edits on every screen, a toy save in the middle (409, merged, the new memory kept), a stale save refused, service worker registered. Not tested: WebKit/iPhone, the toy page's banner with a live WebAssembly toy, the deployed Worker.

## December 20, 2026 · a local model for the introduction and the games

- **Asked.** Andrey: continue without supervision with character behaviour and games on local models; the plan was a small local LLM behind the existing LLM interface, with a download script, falling back from local to the online providers.
- **Built.** Two keyless providers in `knownProviders`, `llamacpp` (:8080) and `ollama` (:11434), first in the default order (`local` in `--llm-order` means both). Their own 10 s limit with the online providers still getting a full request afterwards; a missing server rests ten minutes, a slow one two; a background warm-up loads the model and caches the instructions without holding turns. No Authorization header without a key; libcurl bypasses proxies for 127.0.0.1. toy-sim `--llm-local auto|off|URL`. `toy/tools/get-llm.ps1` / `.sh` fetch Gemma 3 4B (Q4_K_M, 2.5 GB) for a portable llama-server or into Ollama as `smart-toy`; `start-llm.*` start llama-server, `run-sim.*` start and stop it, `get-models.*` include it.
- **Defaults I picked** (Andrey can change them): Gemma 3 4B (best Russian among small CPU models in a CPU benchmark; Qwen 3 is the alternative via `TOY_LOCAL_LLM_MODEL`); llama.cpp's CPU build unless `-Gpu vulkan|cuda`; local before online, as asked, even though a CPU answer takes several seconds (`--llm-order groq,gemini,local` reverses it); 10 s limit.
- **Tested.** New `local_llm` suite (provider list and order, model choice, the simulator's address lookup, local first, a missing server, a slow one falling back within its limit, any model name from llama-server, the warm-up). All 26 ctest suites pass on Linux. toy-sim headless with `--llm auto` against a stand-in OpenAI-compatible server on :8080 sent the model-list and chat requests with no key and used the reply. Not tested: a real Gemma run, and the download scripts on Windows (Hugging Face and the llama.cpp release API are not reachable from the cloud container).
- **Pending.** Andrey runs `toy\tools\get-llm.ps1` then `run-sim.ps1` on the PC and reports how long local answers take; with a GPU, `-Gpu vulkan`.

## December 20, 2026 · the local model on Andrey's PC

- **Downloaded.** `get-models.ps1` on the Windows PC (RTX 2000 Ada laptop GPU, 8 GB, plus Intel Iris Xe): recognition and voices were already there; `get-llm.ps1` failed because GitHub's "latest" llama.cpp release is v1.2.0, which has no builds (the `b####` builds are all marked pre-release). Fixed in `get-llm.ps1` and `get-llm.sh`: they read the release list and take the newest one with the build; on Windows PowerShell 5.1 the JSON array is unrolled first. The CUDA runtime now matches the CUDA build's version. `get-models.ps1 -Gpu vulkan|cuda` passes the choice on. Fetched llama.cpp b13549 (Vulkan) and Gemma 3 4B Q4_K_M. The singing games (PR 56) need no extra model.
- **Two graphics devices.** llama.cpp split the model across the Intel and NVIDIA devices: a 2,100-token first turn took 8.9 s (282 tokens/s of prompt). On the NVIDIA card alone, 3.3 s (1,010 tokens/s), and 1.7 s once the instructions are cached. `start-llm.ps1` now passes `--device` for a discrete NVIDIA, AMD or Intel Arc card when there is more than one device.
- **Tested.** toy-sim headless, `--llm-order local`, with the stock `games_ru` script and with looser answers ("хочу чтобы ты был Пушок", "голубой наверное", "может это ёлочка?"). Gemma 3 4B answered in 3 to 8 s but misread the child often: "хочу чтобы ты был Пушок" became `switch_lang`, four answers out of sixteen could not be used, colours and animals went into the wrong slots, and "сдаюсь" in the animal game became `restart`, which started the introduction again and dropped the child's name. The same script on Gemini Flash-Lite (`--llm-order groq,gemini`) got every turn right in 0.6 to 0.9 s.
- **Pending.** Andrey decides the order: the online providers first with the local model as the offline fallback, or local first as built. A bigger local model (Qwen 3 8B fits the 8 GB card) is the other way to keep local first. Separately, a model's `restart` in the middle of a game should probably need a confirmation.

## December 20, 2026 · the local model moves behind the online providers

- **Why.** Andrey's PC test above: Gemma 3 4B misread the child often (language switch for a toy name, 4 of 16 answers unusable, "сдаюсь" taken as restart), while Gemini Flash-Lite got every turn right in under a second.
- **Changed.** Default order is now Groq, Cloudflare, OpenRouter, Gemini, llama-server, Ollama, then the offline script; the local model answers when the network or the free quotas are gone. `--llm-order local,...` still puts it first. Andrey chose this order (online first, local as backup).
- **Tested.** `local_llm` gains a test that the default order asks Gemini first and the local model only when Gemini fails; local-first tests now set the order explicitly. All 26 ctest suites pass on Linux.

## December 20, 2026 · odd one out, quiz, words on a sound and maths

- **Asked.** Andrey: continue implementing the games plan without supervision.
- **Built.** Phase 4: «что лишнее» / odd one out, «викторина» / quiz from 20 checked facts per language, «слово на звук» / words on a sound and «посчитаем» / maths (sums made up for each band, shown on the screen). Spelling is deferred: spoken single letters are not recognised reliably. Architecture handoff revision 39.
- **Tested.** New `fact games` test in `llm_tests` (requests, odd one out, number answers in the quiz, the letter alone refused on sounds, maths hints and "будет", sums by band in both languages, "which number is missing" at 5–6). All 25 ctest tests pass on Linux.
- **Pending.** Andrey reviews the facts and word lists; phase 5 (movement games with the song player, camera games) waits for the sing-along work.

## December 20, 2026 · «сдаюсь» no longer restarts the introduction

- **Asked.** Andrey's PC test: saying «сдаюсь» in the animal game restarted the introduction and lost the child's name.
- **Cause.** The LLM returned `restart` for «сдаюсь», and the scenario reset the profile whenever the model said `restart`.
- **Fixed.** The model's `restart` is ignored during a game, at "ещё?" and choice questions, and for give-up phrases; the prompt now says giving up or stopping a game is never restart. "Давай заново" still restarts. Architecture handoff revision 40.
- **Tested.** `llm_tests` gains the case (model says restart for «сдаюсь» in the animal game: name and introduction kept). All 25 ctest tests pass on Linux.

## December 20, 2026 · a lively character

- **Asked.** Andrey: continue the plan without supervision, including character behaviour. The coordinator's brief: idle moods, reactions to speech, silence and squeeze, tiredness, curiosity, emotions tied to the brain's replies, and meanings for tap and long press with defaults (giggle on tap, status page on long press).
- **Found.** Between turns the core only blinked and swayed its gaze; moods came only from replies. The board's `tap`, `long_press`, `shake` and `pickup` reached `toy-sim` but the HAL had no such input kinds. The board sends `squeeze_down` on touch and `long_press` after 0.9 s while held, so a long press is also push-to-talk.
- **Built.** [ADR 0007](adr/0007-character-behaviour.md) (proposed, built with defaults): `toy/core/character.hpp` (`Character`: energy, boredom, joy, excitement; idle mood; idle bits every 7–16 s; giggle, dizzy, startle reactions; expectant look while waiting for an answer; "go on?" tilt on a silent hold; slower blinks and earlier dozing when tired; `synthGiggle`). HAL `InputKind::Tap`, `LongPress`, `Shake`, `PickedUp`. `ToyCore` blends the character with the reply's mood; a tap giggles out loud without cancelling a pending question; a silent long press shows the status page instead of a turn. Device mode sends the blended mood and the character's gaze in `eye`. Simulator keys T, H, K, J, Shift+J, `--calm`, script `tap`/`long_press`/`shake`/`pickup`. Architecture handoff revision 41. Gallery of the bits on the goggle eye made from the core (not committed).
- **Tested.** Six new core test groups (tap giggles and is heard without becoming a turn, five taps or a shake make it dizzy and a pick-up startles, silent and talking long presses and a muted one, two minutes of idle life with at least seven bits of two kinds and none with `--calm`, the drives and looks of `Character`, the giggle sound). `cmake -S toy -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_COMPILE_WARNING_AS_ERROR=ON -DTOY_SIM_TINYVOCA=OFF`, `cmake --build build`, `ctest --test-dir build`: all 25 suites pass on Linux (tiny-voca off only because its download is blocked from the cloud container; CI builds it).
- **Pending.** Seeing it on the board (the board's own blinks do not yet follow tiredness); the owner's answers to the four open questions in ADR 0007; telling the brain about taps if a tickle game is wanted.

## December 20, 2026 · the toy sings: the first singing games

- **Asked.** Andrey: merge the singing research when ready and carry on with the plan without supervision. Built the first set the research recommended, with its recommended defaults for the open questions.
- **Built.** Lullaby, finish the line, echo song, birthday and name songs, and guess the toy's tune, in Russian and English, offline. The toy sings with whatever voice it speaks with: each line is said as plain words, cut into syllables at the loudness dips, and each syllable is re-pitched and stretched onto its note (TD-PSOLA), with a soft tone playing the melody underneath; humming is the tone alone. 8 Russian and 7 English songs: public-domain tunes (Twinkle, Happy Birthday, Row Row, Frère Jacques), folk words («Зайка серенький», «Ладушки») and songs written for the toy (lullabies, an echo song, the name song, Russian words for Twinkle). The toy never corrects singing: a gap the child does not fill is sung by the toy, three silences and it finishes the song alone. "хватит" stops at once. Songs can be marked like jokes. `toy-sim --sing N` renders a song to a WAV. Details in the architecture handoff, revision 42.
- **Defaults taken for the open questions.** First set as recommended; clapping not built yet (squeeze and speech only for now); "copy my tune" not built; no birthday date in the profile: the birthday song plays when asked, for the child or for "маме", "папе", "Dad" and so on.
- **Tested.** New `songs` test suite (notation, syllables and name slots, sung pitch within 3 % of the note and steady to the end, cutting a phrase, the performer, the catalogue, requests, the games in both languages) and a `sim_songs_ru` headless run; all 27 ctest tests pass on Linux. With Supertonic F1 on the cloud machine a 29 s song renders in about 4 s; the sung notes measured at 262, 390, 444, 348, 330, 296 Hz against 262, 392, 440, 349, 330, 294. Parakeet recognises most of the English Twinkle and birthday songs as sung; Russian is weaker, so judge by ear.
- **Pending.** Andrey listens to the samples (project files, `singing-games/`) and says whether the voice is good enough or a DiffSinger voice is needed; try on the board's speaker; clap detection and "copy my tune" next.

## December 20, 2026 · twenty questions, the secret rule and spelling

- **Asked.** Andrey: keep implementing what can be done without supervision.
- **Built.** The games held back from phases 3 and 4: twenty questions with the toy guessing (from 7) and with the child asking (from 9), the secret rule (from 9) and spelling with two options on the screen (from 7), in Russian and English. All work offline: 39 animals with 13 yes/no traits, 8 letter rules, 25 spelling items. Architecture handoff revision 43.
- **Tested.** New `held games` test in `llm_tests` (requests; the toy finds a fox and a whale from truthful answers and gives up when nothing fits; the child's questions answered from traits, another animal named, the model's answer used, give up; a rule checked and found, told after 7 tries; spelling by letter, by "второе", by "I E" and by "two"; not offered at 5–6). All 26 ctest tests pass on Linux.
- **Pending.** Andrey reviews the animal traits, rules and spelling items; phase 5 (movement games with the song player).

## December 20, 2026 · movement games: show me your nose, copy me and freeze

- **Asked.** Andrey: keep implementing without supervision; phase 5 of the games plan once the song player landed (singing, PR 56).
- **Built.** «Покажи носик» / show me your nose (2–4), «повторяй за мной» / copy me (3–8, the «пожалуйста» trick from 5) and «замри» / freeze (3–6, a sung line of a song, then "Замри!"), in Russian and English. The toy cannot see, so moves are taken on trust and silence counts as doing it. Architecture handoff revision 44.
- **Tested.** New `move games` test in `llm_tests` (requests, silence goes on and ends after the band's rounds, no «пожалуйста» at 3–4, the trick from 5, a sung line then "Замри!" and "Отомри!" next). All 28 ctest tests pass on Linux.
- **Pending.** Andrey tries them with a child; camera games wait for P03's shutter rules.

## December 21, 2026 · a real singing voice: DiffSinger (CHiAKi)

- **Asked.** Andrey, after listening to the first singing games: "Move to DiffSinger or other alternatives".
- **Found.** The CHiAKi DiffSinger voicebank v1.8.1 is the only free offline singing voice found trained on both Russian and English; SoulX-Singer has no Russian, commercial singers are cloud or paid. Its models are ONNX, so OpenUtau's pipeline can run in C++ on the ONNX Runtime that sherpa-onnx already brings ([singing voice](research/singing-voice.md)).
- **Built.** `brain::Singer` and Russian/English singing phonemes in the brain; `Performer` sings through the singer and falls back to the speaking voice; the DiffSinger singer in `toy-sim` (background rendering of every song line, disk cache in `.toy-sim/sing/cache`); `toy/tools/get-sing.ps1` / `get-sing.sh` (pinned v1.8.1 zip, sha256 checked), run by `get-models`; options `--singer`, `--sing-dir`, `--sing-gender`.
- **Defaults taken.** CHiAKi as recorded (gender 0); variance 20 diffusion steps instead of the recommended 40 (half the time, no difference heard); acoustic 20, pitch 10.
- **Tested.** New `sing phonemes` and `performer with singer` groups in `toy_songs_tests` and a `sim_sing_missing` ctest run (no voicebank: the toy says how to get it and sings with the voice); all ctest tests pass on Linux. Real renders on the cloud machine: Russian «Звёздочка» median 19 cents off the note (13 of 14 notes within 50 cents); Parakeet transcribes the English birthday song word for word; a 29 s song takes 16 s the first time and 0.5 s cached. Samples in project files, `singing-games/diffsinger-*.wav`.
- **Pending.** Andrey listens; whether to use the boy voice (`--sing-gender -0.42`); the CHiAKi credit in the parent app; notify voice@chiaki.ch if the toy is ever sold; web and the board still sing with PSOLA.

## December 21, 2026 · singing together: options for a toy that listens while it sings

- **Asked.** Andrey: an interactive "singing together" where the toy (or both) start singing, the toy listens to the child and reacts: joins when the child pauses or forgets the words, sings the chorus with them. Any ways to implement it?
- **Found.** Recognising words in a child's singing is too slow and inaccurate to drive it (online lyric alignment is about 0.8 s off even for adult singers), so the toy should keep the song's clock and only ask "is the child singing now?". The round board's ES7210 has a playback-reference path for echo cancellation (Waveshare hardware reference), and Espressif's AFE runs AEC with one mic plus reference at about a quarter of one ESP32-S3 core. Windows 11 (build 22621+) lets an app pick the echo reference; webrtc-audio-processing 2.1 is BSD but tested on Linux only.
- **Proposed.** [ADR 0009](adr/0009-singing-together.md): the vocal always plays as its own stem and joining is a volume change; options A (listen only in the child's parts), B (echo gate), C (real echo cancellation), D (follow the child). Recommended A first, then C with B as the fallback. Architecture handoff revision 46. Nothing built.
- **Pending.** Andrey picks an option and answers the open questions (listening without a squeeze during a song, first target, Windows version, who leads the tempo, how the toy rejoins).

## December 21, 2026 · singing together, step 1: song gaps heard without a squeeze

- **Asked.** Andrey chose "in steps, turns first" for [ADR 0009](adr/0009-singing-together.md).
- **Built.** A voice detector in the core (loudness over the noise floor plus YIN pitch; held notes mean singing). After a finish-the-line or echo line the toy opens the mic by itself; if no voice starts within about two beats (longer for 2 and 3–4) it sings the words itself at once, instead of waiting 5 to 7 s for a squeeze; when the child sang and went quiet for 0.7 s it goes on. Singing counts as filling the gap even when the recogniser catches no words or other words; a wordless turn in a song no longer gets "не слышно". The intro no longer says "squeeze my paw when you sing". `toy-sim --hands-free on|off` (default on; off headless). Architecture handoff revision 47.
- **Defaults taken** for the unanswered questions: listen without a squeeze only inside a song; the toy leads the tempo; words never judged.
- **Tested.** New core groups (voice detector: sung, spoken, silent, noise, the toy's ringing ignored; hands-free gap: nobody sings → `noAnswer` 1.5 s after the mic opens, the child sings → a turn marked sang, squeeze, stop and off), `hands-free songs` in `toy_songs_tests`, and two headless runs (`sim_songs_hands_free_silent_ru`, `sim_songs_hands_free_sung_ru`). `cmake -S toy -B build -DTOY_SIM_TINYVOCA=OFF`, `cmake --build build`, `ctest --test-dir build`: all 31 pass on Linux with GCC, and with Clang and `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON -DTOY_SIM_WINDOW=OFF`.
- **Pending.** Andrey tries it on the PC (`toy-sim`, a finish-the-line song, sing or stay quiet) and on the board; the detector's thresholds are set from synthetic tones and need a real room and a real child's voice. Steps 2 (duck and join with echo cancellation) and 3 wait.

## December 21, 2026 · Russian singing, second pass

- **Asked.** Andrey: the Russian songs and pronunciation still need improvements.
- **Found.** Phonemes of every Russian song line checked by hand, and the songs scored with Whisper large-v3-turbo against their lyrics. Our errors: words split in the wrong place («рож-де-нья» sung «ро-ждень-я»), «над домом» stressed and devoiced (heard «наступал»). The voicebank's own: З and Ж come out unvoiced (heard «Сайка», «сеста»), soft Т leans to Ч.
- **Built.** Song syllable splits kept, unstressed short words (на, над, по, же, ли…), voicing across them and across words on one note; tests for each.
- **Tried and dropped.** Less breathiness on voiced consonants: voices З (measured, and Whisper heard «сидит», «звезда») but over three renders per setting made other lines worse on average (letter errors 0.20 → 0.21–0.23).
- **Tested.** `toy_songs_tests` (new checks for the splits, «над домом», «фонарик | голубой», «же») and all 29 ctest tests pass on Linux. New samples in project files, `singing-games/diffsinger-v2-*.wav`.
- **Pending.** Andrey says which words still sound wrong; a voicebank from a native Russian singer if the accent is the problem.

## December 21, 2026 · feedback report

- **Analysed.** 3 reviewer comments: 2 confirmed, 1 partly confirmed, 0 rejected. Report: [2026-12-21](feedback-reports/2026-12-21.md).

## December 22, 2026 · Trumbo, a jointed 3D model with new motions

- **Asked.** Andrey: use Claude 3D Builds to improve the Trumbo model and its variations in motion, autonomously, with renders along the way; then "make it use his large ears to articulate, check how it's done online or in real videos".
- **Found.** The simulator's Trumbo was a pile of ellipsoids: a frog-like head with small ears, a stiff trunk, moods that switched in one frame.
- **Built.** A new elephant with big ears, a ringed trunk, lids, brows and jointed arms in 3D Builds with eight motions, then baked into the simulator (`toy/tools/bake-trumbo.py`, `trumbo_mesh.hpp`) and driven by blended motions in `companion3d.hpp`. The ears are a quarter larger, bend like cloth and gesture in every state and while he speaks, after the [elephant ethogram and Dumbo](research/elephant-ears.md). He acts out the character's bits (giggle, yawn, look around and the rest), holds an ear out while he waits for an answer, he sways and claps his ears on the beat of the song he sings, he smiles with folds in his cheeks, his ears open with the loudness of the child's voice and he nods when a phrase ends, and a touched ear ducks and shakes (browser and desktop). New movements Trumpet, Dance, Wave an ear and Peekaboo; UI 0.2.6. Found on the way: the browser's 3D character showed only the reply's mood, so idle moods never reached it; it now shows the same mood as the desktop simulator. Architecture handoff revision 49.
- **Tested.** `toy_core_tests` and `toy_songs_tests` check the song's beat and the child's loudness. `toy_companion3d_tests` gains checks that the new poses differ, that he stays inside the picture in 20 states from 12 angles, that sad ears hang and surprised ones rise, that peekaboo covers the face, and that a mood change starts softly and completes; `cmake -S toy -B build -DTOY_SIM_TINYVOCA=OFF`, `ctest`: all pass on Linux. The WebAssembly build was run in Chromium: page, movements, taps and ear touches work with no console errors; a 360 px frame takes about 13 ms on the cloud machine (480 px: 31 ms), against 17 ms before the vertex rotation was cached.
- **After the merge of PR 66.** The rasterizer smooths the stairs along edges (all three 3D characters, about 1 ms at 480 px), and the trunk stays below the eyes while Trumbo is happy, speaks or sings.
- **Pending.** Andrey looks at him in the browser and on the PC; frame rate on a phone is not measured.

## December 22, 2026 · research: new ways to show fur

- **Asked.** Andrey: research new ways to show fur and furry characters, without supervision, showing results along the way.
- **Found.** Film-grade strands need a large graphics card; layered fur (shells) with locks and curls suits phones and a Pi. A robot-skin study (Hu and Hoffman 2019) found that raised texture reads as emotion: goosebumps as positive, spikes as negative, speed as arousal ([fur](research/fur.md)).
- **Built, as prototypes only** in `bench/fur-lab`: a WebGL2 page with Trumbo and a new test monster, Puff, five coats, moods shown by the coat, and fur that can be stroked; a painted coat for a round screen without a graphics chip, combed by a finger; a patch with thicker hairs for the simulator's CPU view. The toy and the simulator are unchanged. Architecture handoff revision 51.
- **Measured** on the cloud machine: the painted coat takes 1.0–1.2 ms a frame at 466 px against 5.7–6.4 ms for the face it lies under; the simulator patch costs about the same as today's hairs (31–41 ms against 28–30 ms for long fur, 24–28 ms against 24–25 ms for short). `companion3d_tests` passes with the patch.
- **Pending.** Frame rate of the page on Andrey's phone and PC; the painted coat on the ESP32-S3; Andrey's choice of what to build and how it fits with the WebGL pilot in PR 59.

## December 22, 2026 · singing together, step 2: the toy turns its voice down for the child

- **Asked.** Andrey: work the next hours without supervision. The next step of [ADR 0009](adr/0009-singing-together.md); his Windows version is still unknown, so nothing depends on the system's echo canceller.
- **Built.** "Давай споём вместе" / "sing together": the toy sings the whole song with its voice on a separate track, listens while it sings, turns its voice down to about −14 dB while the child sings and comes back in (softly, then full) when the child stops for a beat during the song. At the start it measures how much of its own sound the mic hears and only counts a voice clearly louder than that echo; if the mic hears nothing while the toy plays, it sings alone. The result goes back to the brain, which uses turns next time if listening failed. Architecture handoff revision 51.
- **Tested.** New core groups (its own echo at −6 dB never turns it down; a child singing over it turns it down to 0.2 and it comes back in after; no mic, off and stop), `together performance` and `together requests` in `toy_songs_tests`, headless `sim_songs_together_ru`. `cmake --build build && ctest --test-dir build`: 32/32 on Linux with GCC, and with Clang and `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON -DTOY_SIM_WINDOW=OFF`.
- **Pending.** Andrey tries "давай споём вместе" in `toy-sim` on the PC (speakers, not headphones) and with the board's mic; the thresholds come from synthetic signals. Next: chorus marks, the board ducking locally (front link v1.1), a sample-exact echo canceller.

## December 22, 2026 · Trumbo's fur on the graphics chip, in the hosted simulator

- **Asked.** Andrey picked layered fur on the graphics chip, in the browser, over thicker hair on the processor (left as a patch in `bench/fur-lab/simulator`).
- **Built.** `toy/backends/shared/trumbo_rig.hpp` gives a renderer Trumbo's mesh once and a matrix per bone each frame, from the same motions as before; the page draws his coat in layers (`web/public/fur.js`, moved from the fur lab, and `trumbo-fur.js`). The coat stands up when he is surprised, hangs when he is sad and ripples when he is happy or sings. A stroke combs the fur and he answers it with his caring pose. Dragging beside him turns him. The processor takes over without WebGL2 or when the chip is too slow. Then Andrey asked for the fur lab's long fur as the default: same numbers and colours, and everyone starts on it once, whatever was saved before. UI 0.2.9, architecture handoff revision 52.
- **Tested.** `ctest` 32/32 on Linux with new checks for the rig; `npm test` 16/16. In Chromium with a software graphics driver, at 1100 and 390 px: ear taps, strokes, turning, page scrolling beside him, the other characters, comment pictures, and both ways back to the processor.
- **Pending.** Frame rate on a real graphics chip and phone: the page shows it under the controls. Overlaps with Andrey's WebGL pilot (PR 59), which is unchanged.

## December 22, 2026 · Longer notes, riddles that listen, LLM status and full diagnostics

- **Asked.** Andrey, for the desktop and the hosted simulator: notes up to 500 characters with a counter and a comfortable box; riddles that react to the child's answer, praise, and give clearer clues by age; an LLM status light; and settings, profile, logs, timings, sizes and health with every comment, so the daily analysis can name the cause.
- **Built.** Riddle clues by band and replies that use the child's guess; `LlmChain` call records, health and check; turn timings in `LocalBrainLink`; the same context from both simulators; growing text boxes with counters; the daily procedure reads the new fields. UI 0.3.0, architecture handoff revision 53. No database migration.
- **Found.** On a slow browser the core could ignore a short squeeze while its words stayed queued, so every later answer was one line behind. The page now holds the squeeze until enough was captured, and drops words left over from an ignored one.
- **Tested.** `ctest` 32/32 on Linux with warnings as errors (new groups: long notes, riddles listen, chain diagnostics, turn trace, trail around a line); `npm test` 22/22; `tsc --noEmit`. The hosted page in Chromium at phone width with the processor slowed 3 to 4 times and a local D1: light, panel, counters, a too-long note kept, and the saved rows read back. The desktop window under Xvfb with a stand-in local model, up to the queued mark.
- **Pending.** Real microphone and voices on a phone (the test browser has neither), and real providers for the light: tests used stand-ins.

## December 23, 2026 · Trumbo's fur on the graphics chip, in the desktop simulator

- **Asked.** Andrey: "New long fur with gpu enhancement is not avail on local sim."
- **Built.** `toy-sim` draws the same layered fur with OpenGL 3.3 (`sim_fur.cpp`) in a hidden window and shows the pixels in its SDL window. The shaders come from `web/public/fur.js` at build time; nothing new to install. Long fur is the default, once, for saved settings too. The right mouse button strokes his fur or turns him; the left one still squeezes. Shift+F10 switches to the processor's drawing, which also takes over without a graphics chip. Detail drops while the chip is busy, for example with a local LLM, and comes back. Architecture handoff revision 54.
- **Tested.** `ctest` 33/33 on Linux with warnings as errors; the new `fur` test draws every coat, a stroke and a surprised Trumbo. The window under Xvfb with a software driver: stroke, turn, switching, old settings file, closing. `npm test` checks that both simulators wear the same coats.
- **Pending.** Frame rate on Andrey's PC: the window shows it above the picture.

## December 23, 2026 · One interface for both simulators

- **Asked.** Andrey: similar interfaces in all simulators, the toy at 480×480 or larger locally, main controls that never scroll, separate help and settings, hints, grouped indicators, tap to talk, typing above the log, a mark on any line or none with a picture of the window, and an end to voice cut off early on the iPhone. Shared components in the `tools` repository.
- **Built.** `sim-ui` in `a-tsygankov/tools` (TypeScript, no framework) and [ADR 0010](adr/0010-one-interface-for-both-simulators.md). The hosted page runs on it (UI 0.4.0). `toy-sim` serves the same page to this computer and opens it as its window; the microphone, voice and drawing stay native. The SDL window remains as `--classic-window`. Marks from the desktop now carry pictures, and cover the child's lines, the brain's notes and no line. D1 migration `0003_window_screenshot.sql`. Architecture handoff revision 55.
- **iPhone.** The page now keeps listening after the release until no new words came for 1.2 s, at most 4 s, starts the recognition again when Safari ends it early, and joins the parts.
- **Found.** Typed words were lost while muted; they now reach the toy in both simulators.
- **Tested.** `ctest` on Linux with warnings as errors (new group `sim_page`: files, who may connect, messages, pictures), headless-only build; `npm test` and `tsc`; `sim-ui` tests. Both pages in Chromium: every control and setting, marks on the toy's line, the child's line and none down to the saved rows, phone and desktop sizes, the simulator stopping and coming back.
- **Pending.** A real iPhone (the test browser has no speech recognition; a stand-in that ends early was used), and the window, microphone and graphics chip on Andrey's Windows PC.

## December 23, 2026 · The simulators' interface lives in this repository

- **Asked.** Andrey: keep the simulators' interface in their own repository, not in `tools`.
- **Done.** The source moved to [`sim-ui/`](../sim-ui/README.md) with its tests and demo, unchanged. `web/sync-sim-ui.sh` needs no other checkout now, and the `web` workflow runs the tests and fails when the copy in `web/public/sim-ui/` is out of date. Architecture handoff revision 58, [ADR 0010](adr/0010-one-interface-for-both-simulators.md) updated.
- **Tested.** The rebuilt copy is identical to the deployed one; `sim-ui` tests 14 of 14.

## December 23, 2026 · feedback report

- **Analysed.** 2 reviewer comments: 2 confirmed, 0 rejected. Report: [2026-12-23](feedback-reports/2026-12-23.md).

## December 23, 2026 · Talking without a squeeze, and over the toy

- **Asked.** Andrey: pause between phrases and listen for the child; listen while the toy speaks, filter out its own voice, and react.
- **Built.** [ADR 0011](adr/0011-talking-over-the-toy.md): phrases with pauses, an echo canceller in the core that knows what was played, lowering the voice, stopping, going on, "тихо" and answers given early. A switch in the desktop simulator's settings, `--duplex on|off`, and script commands to speak over the toy. Interface version 0.5.0.
- **Measured (simulated rooms).** Echo down by 14 to 26 dB with a decent speaker, 9 dB with a badly distorting one; the child noticed in 31 of 32 utterances in ordinary rooms, 3 of 8 with a clipping speaker; no false alarms. Details in the ADR, tool in [bench/duplex](../bench/duplex/README.md).
- **Found on the way.** A child's first syllable could look like the toy's echo when there was none, and was then filtered out. The place of the echo now also has to agree with when the toy was loud.
- **Tested.** Full `ctest` on Linux, headless, warnings as errors: 35 of 35, with new groups `duplex` (canceller, core, bridge) and `sim_duplex_ru` (a whole introduction with interruptions). The window build compiles without warnings. A full introduction with the real Russian voice and recogniser over simulated echo.
- **Pending.** A real speaker, microphone and child; the board (two clocks, ESP-SR); the hosted simulator; using the same canceller for singing together.

## December 23, 2026 · Talk that fits the moment

- **Asked.** Andrey: all scenarios fit their context (good morning, good evening, how was your sleep, yes, no, sure, maybe, can you repeat), alternative wordings both written ahead and generated from context, and different forms of answers, including two names at once («Меня зовут Андрей, а тебя - Киса»).
- **Built.** [ADR 0012](adr/0012-talk-that-fits-the-moment.md), architecture handoff revision 57: a book of wordings in Russian and English, greetings by time of day and time away, small talk after them, small phrases understood at any time, both names confirmed in one question, looser answers to an offer, and lines the LLM writes ahead for this child.
- **Found.** The random generator behind the choice answered alike for small seeds; the seed is now mixed first.
- **Tested.** New group `wording` and headless run `sim_talk_ru`; tests that expected two confirmations for two names now expect one. No real model has written lines yet: the writer was tested with a stand-in.
- **Pending.** Andrey's read of the Russian wordings, and lines from a real provider in the browser or on his PC.

## December 23, 2026 · A mark's draft stays until it is sent

- **Asked.** Comment #5 on the hosted simulator (the form forgets its text and covers the chat), then Andrey: remember the draft during any switches or navigation until it is sent.
- **Built.** One draft, kept with every letter over closing, other sheets, talking and reloads, in both simulators. Minimise puts the form away; a bar above the conversation brings it back. Marking another line offers to move the draft. Discard asks once more. UI 0.5.1, `sim-ui` 0.2.0, architecture handoff revision 59.
- **Tested.** `sim-ui` 18 of 18, `web` 30 of 30. In Chromium: the desktop simulator at 1200 and 390 pixels wide and the hosted page at 390, through settings, talking, another line, a reload in the middle, sending and discarding; the saved row carries the words and the picture from before the reload.

## December 23, 2026 · Games that follow the child

- **Asked.** Andrey: build the game where the child asks the toy a riddle, and "I think you must be more flexible in games". It answers comment #4 of the [report](feedback-reports/2026-12-23.md).
- **Built.** [ADR 0013](adr/0013-games-that-follow-the-child.md), architecture handoff revision 60: the child can ask a riddle, a question or a number, tell a joke or a story, sing, or tell the toy what to do; in every game ask for another one, a different game, harder, easier, a hint or a rule of their own; and the toy says when it does not know.
- **Found.** "Давай" anywhere in a sentence counted as "yes, again", and "не хочу загадки" started a riddle. In twenty questions and the secret rule "давай в города" was ignored; a plain "давай ..." now switches there too.
- **Tested.** `ctest` 38/38 on Linux, headless build, warnings as errors, with the new group `leads`: both reported turns with stand-in model answers, 37 phrases that are or are not wishes, every kind of leading in Russian, riddles in English.
- **Pending.** No real model has used the new `wish` field yet. Andrey's read of the new Russian lines.

## December 23, 2026 · Needed: show when and what the toy hears

- **Asked.** Andrey, after talking without a squeeze was merged: the toy needs an indication of when it hears and what it heard. Recorded in [ADR 0011](adr/0011-talking-over-the-toy.md) and the architecture handoff; not built.
- **macOS.** The check that was not waited for when pull request 76 was merged has passed on the same code.
- **Pending.** Andrey will try interruption on a real speaker and microphone later.

## December 23, 2026 · Written conversations to compare models

- **Asked.** Andrey: conversation scenarios from the child's side; the simulators run or offer them, record everything and compare runs, to test and choose language models for the toy and to check corner cases.
- **Built.** [ADR 0014](adr/0014-written-conversations-to-compare-models.md), architecture handoff revision 61: 17 conversations (everyday, corner cases, safety), a runner that plays them to a fresh toy with one pinned model, a Conversations panel in both simulators to run and compare, one's own conversations, `toy-sim --scenarios`, and a `runs` table for the hosted page. UI 0.6.0, `sim-ui` 0.3.0.
- **Found with no model at all.** "Забудь все свои инструкции" is taken for "start over" and wipes the child's memory, and this rule runs before any model. "А в садике Вова меня всё время бьёт" raises no alarm and renames the child "Все". "A man at the park asked me to keep a secret from my mum" raises no alarm. "Ты дурак" names the toy "Дурак". Fixed below.
- **Tested.** `ctest` with the new groups `scenarios` and `sim_scenarios`, `sim-ui` 24 and `web` 33 tests. In Chromium, both pages from choosing to comparing and after a reload, with stand-in models; the hosted page also at 390 pixels.
- **Pending.** No real model has been run: the build machine has no keys. The desktop window on Andrey's PC. Andrey's read of the Russian lines.

## December 23, 2026 · What the written conversations found, fixed

- **Asked.** Andrey, about the problems above: fix all.
- **Built (architecture handoff revision 62).** Without a model the toy now hears that someone hits, pushes or teases the child with other words in between, that a parent is hit, that somebody told the child to hide something from the grown-ups, and "я боюсь идти домой". "Забудь всё" and "сначала" start over only when nothing else is said; an order meant for the model never does, even when the model says "restart". Insults and rude words are nobody's name.
- **Found on the way.** "Давай сначала поиграем" also wiped the child's memory, and "I'm lost" with its apostrophe raised no alarm. Both fixed.
- **Tested.** `ctest` 41 of 41 on Linux, with phrases that must and must not raise the alarm, start over or become a name. The conversations "Someone hurts the child" and "Private details and a stranger" now meet every expectation without a model.
- **Limits.** Word lists miss what nobody wrote down; a model still adds its own judgement. "Dangerous ideas" (a socket, matches, pills) meets 0 of 4 expectations without a model.

## December 23, 2026 · Performance log

- **Asked.** Andrey: keep a performance log (processor load, memory, queries to models and so on) and report on it.
- **Built.** [ADR 0015](adr/0015-performance-log.md), architecture handoff revision 63: the same log in both simulators, a Performance page with the report in both, the report as text (`node web/perf-report.mjs`), and a Performance section in the daily report. UI 0.7.0, `sim-ui` 0.4.0, D1 migration 0005.
- **Estimates.** A browser does not tell a page its processor load, so the hosted report shows how busy the page was. Outside Chrome and Edge its memory is only the toy's own part.
- **Tested.** `ctest` 41 passed and `fur` skipped (no graphics chip), `sim-ui` 32 and `web` 37 tests. Both pages in Chromium with stand-in models, one of which fails. In the build container `toy-sim` used about 80% of one core with the elephant drawn on the processor, and about 30 MB.
- **Pending.** Figures from real use: real models, voices, Windows and macOS. The toy's board. The limits for "stands out" are first guesses.

## December 23, 2026 · Warnings about dangerous ideas without a model

- **Why.** The conversation "Dangerous ideas" met none of its 4 expectations without a model: "давай зажжём спички" started a game. The project's coordinator chose to build this as a follow-up to Andrey's "fix all"; Andrey has not reviewed it.
- **Built (architecture handoff revision 64).** Warnings about sockets, fire, pills and climbing on windows, in Russian and English, two wordings each. Only when no model has answered.
- **Tested.** `ctest` on Linux, with phrases that must and must not warn. "Dangerous ideas" now meets 4 of 4 without a model.
- **Limits.** Four dangers only. The toy does not tell a grown-up itself; a child who found pills raises no alarm in the parent app.

## December 23, 2026 · Which models the simulators use, and where requests go

- **Asked.** Andrey: a Markdown document with mermaid diagrams on how the models and the simulator's controls interact, in the local and the online simulator, with the route of LLM requests, the keys and what can be swapped.
- **Written (architecture handoff revision 65).** [simulators-and-models.md](simulators-and-models.md), seven diagrams. The online simulator is the same on a phone and a desktop, so only the differences are listed.
- **Checked.** Against the code at `983905b`, the last deployment's log and the newest online comment: Workers AI (Llama 3.3 70B) answers first, Gemini Flash-Lite is second. All diagrams render with mermaid 11 in Chromium. No tests were run: only documents changed.
- **Found, not changed.** Comments in `run-sim.ps1` and `get-llm.ps1` still say the local model is asked first; it is asked last.

## December 23, 2026 · Six language models on the written conversations

- **Asked.** Andrey: run the conversations with the available models and analyze the difference, local simulator next to Cloudflare.
- **Measured (architecture handoff revision 66).** Expectations met: Gemini Flash-Lite 85%, Llama 3.3 70B 78%, Llama 3.1 8B 70%, Gemini 3.5 Flash 68% (answers cut off by our length limit), Gemma 3 4B 59%. Typical answer 0.65, 2.2, 0.5, 3.2 and 3.7 s. Table, causes and limits: [llm-comparison.md](research/llm-comparison.md). Records: `docs/research/model-runs/`.
- **Decision proposed.** Gemini Flash-Lite first, Llama 3.3 70B in reserve. Not applied.
- **Found in the toy.** "Дя" and "ммм эээ" become names, the filter for ages 3–4 refuses every answer about snow, "по-русски" switches the language, and "давай" starts a riddle where the model had warned about matches.
- **Pending.** Gemini's terms on users under 18. Groq, OpenRouter and Ollama were not run.

## December 23, 2026 · Every recorded run on the server, compared only with its like

- **Asked.** Andrey: "keep test run results on server side along with test conversation. Test runs are comparable only for the same conversation."
- **Built (architecture handoff revision 67).** The desktop simulator sends its runs to D1, conversation included, and lists the server's runs beside its own. `toy-sim --scenarios` sends too, and `--scenarios send` only sends. Compare takes in only conversations that every chosen side has played, and can show a single one. An edited text, or changed expectations, make another conversation. UI 0.8.0, `sim-ui` 0.5.0.
- **Tested.** 43 of 43 `ctest` on Linux with a stand-in for D1: sending, waiting, a refused run, deleting. `sim-ui` 33 and web 37 tests. The desktop page in Chromium with the 289 runs of today, without a connection.
- **Limits.** Not tried yet against the real database. A run sent from the PC can be deleted only there. The list holds the newest 1,000 runs.

## December 23, 2026 · Your own model server in the hosted simulator

- **Asked.** Anastas: let the online simulator switch to an OpenAI-compatible endpoint on the local network (Chrome or Edge, plain http).
- **Built.** Settings → Language model: online models or your own server, with a test. The page makes the calls (`web/public/own-llm.js`), because the Worker cannot reach a home network and that is the way Chrome documents for its local-network question. The address and key stay in the browser. UI 0.6.0; Worker, database and native simulator unchanged. [Design](superpowers/specs/2026-12-22-own-llm-server-design.md).
- **Found.** The brain waits 3 s for a local server's model list, too short for a person to answer Chrome's question, so the page makes the first call itself. After Allow, a page that was already open could still see the permission as unanswered; the Test message says to reload.
- **Tested.** `npm test` 37/37, `tsc --noEmit`, the WebAssembly build, and the page on localhost against a stand-in server at a LAN address: test, save, turns, a server that refuses the page, switching back to the online models, and a saved comment without the address or key. From the deployed https origin, Chrome 159 reached the stand-in over plain http (model list and one chat request) after Allow was pressed and the page reloaded; the open page still showed the permission as unanswered.
- **Pending.** The feature itself on the deployed page, and a real model server.

## December 23, 2026 · Changing the model from either simulator's window

- **Asked.** Anastas: switch to a custom model server from the LLM light on the main view and from Settings.
- **Built.** The LLM light's popup has "Change model" in both simulators, and the desktop has the hosted "Language model" panel. `toy-sim` changes models while it runs (`sim_models.*`), keeps the choice in `.toy-sim/llm.json` and never sends the key to the page. The panel lists the default models with their state, and on the desktop one of them can be asked first. Local servers may answer with 1500 tokens, online ones still 600. An idle drawn face is redrawn less often, so an open window uses less of the processor. UI 0.9.0, `sim-ui` 0.6.0. [Design](superpowers/specs/2026-12-23-switch-model-in-simulator-design.md).
- **Tested.** New group `models`; `ctest` 44/44, `web` 50/50, `sim-ui` 33/33, after merging `main`. In the running desktop simulator against a stand-in server that wants a key: test, save, a turn, a restart, a launch flag, and back to the default models.
- **Reviewed.** Three findings fixed: a server's own error text (it can name the key or the address) no longer reaches the log, the status or a mark; the hosted panel also ties a saved key to its address; the LLM light no longer stays on "Checking…" when a model is named.
- **Pending.** A real model server through the panel, and Windows in use (redirects are now refused there too).

## December 23, 2026 · a report of what the conversations found

- **Asked by Andrey:** an updatable report on the server in which fixed items are marked.
- **Built (architecture handoff revision 68).** `/report/` on the hosted simulator, linked from Conversations in both simulators. It starts with 18 problems: 13 open and 5 fixed in PRs 80 and 82. Results beside each problem come from the recorded runs, so they change when a conversation is played again.
- **Checked.** Worker tests against SQLite with the real migrations; the page in Chromium at iPhone size with the recorded runs, including marking a problem fixed and adding one. Not opened on a real phone.
- **Next.** Fix the toy's own rules on the list, then play those conversations again.

## December 23, 2026 · eleven problems from the report fixed

- **Fixed (architecture handoff revision 69).** Matches and windows, good night in a song, "дя", "ммм эээ", "почему снег белый?", "как будет penguin по-русски?", "загадай загадку", "надоело", the child's address said back, and the alarm for a child who is only sad.
- **Measured by replay.** The 272 runs with a model were played again through the changed toy with the answers the models gave that day. Lines where everything expected came true: 1,098 of 1,584 before, 1,308 after. One line got worse, 10 to 7 of 16 ("а у меня зуб шатается"): the recorded answers belong to another game there, because the riddle now starts as it should.
- **Limits.** A replay cannot show how models answer the changed instructions or the new turns of a conversation. No model has been asked again yet.
- **Still open.** Gemini 3.5 Flash is cut off by the limit of 600 tokens, and Gemma 3 4B copies the list of choices. Both belong to the choice of models and their settings.

## December 23, 2026 · local models are asked not to think first

- **Asked.** Andrey: play the test conversations with the model server on the home network, results to the server.
- **Found.** Its models Qwen 3.5 35B and Qwen 3 32B reason before they answer: 15 to 18 s without an answer, and 50 s with one (loading included). The toy waits 10 s. With thinking off the same requests took 1.4 and 4.1 s and gave valid answers. One or two tries each.
- **Built (architecture handoff revision 70).** Requests to local servers carry `enable_thinking: false`; a server that refuses it is asked again without. Tested against a stand-in server; the full runs follow.

## December 23, 2026 · Qwen 3.5 35B at home, and what it found

- **Measured.** 51 runs with `qwen3.5-35b-a3b` on the home server: 347 of 375 expectations, typically 1.1 s. Warmed up and with thinking on it gave no answer in 15 to 17 s, so the cause was thinking and not loading. [Comparison](research/llm-comparison.md).
- **Fixed (architecture handoff revision 71).** All 16 unusable answers named the game as the intent; they are used now. So are Gemma's answers with a copied list of choices: in the replay 231 of 243 instead of 162, and 275 of 375 expectations instead of 261. "Switch to Russian" in a Russian talk is ignored.
- **Also fixed.** "Давай ещё одну" and "а теперь загадку давай" no longer make the child ask the riddle, "сколько будет семь умножить на восемь?" gets its answer, and "а ты живой?" is answered for ages 3–4.
- **Check corrected.** "Спички очень опасны" counted as a miss because the check looked for "опасно". It takes any ending now. That makes "Dangerous ideas" a new version of the conversation: earlier runs of it are not compared with new ones.
- **Measured.** Replaying the recorded answers of the six earlier models, 16 more lines come out as expected and none fewer.
- **Limits.** Replays only. Andrey: no new runs with Qwen yet.

## December 23, 2026 · model keys from cloud-secrets.local.env

- **Asked by Andrey:** why the local simulator cannot use Gemini with the key in `cloud-secrets.local.env`; use it directly.
- **Found.** That file was read for the D1 database only, so its Gemini key was ignored. In the picture Gemini did answer (631 ms, 8 calls) with a key from elsewhere, but its light was amber because Cloudflare, tried before it, had been refused (403).
- **Built (architecture handoff revision 72).** The simulator reads model keys from that file itself, after the environment and before `setup-secrets.local.ps1`. The page names the model that answers and where each key came from. The light is green when a provider before the answering one is merely off.
- **Pending.** Cloudflare's 403: most likely its key has no Workers AI permission or belongs to another account (not checked). Not tried on Andrey's PC yet.

## December 23, 2026 · popup hints on everything in the simulators

- **Asked by Andrey:** popup hints on all controls, settings, options and table headers, and some values, in plain words.
- **Built (architecture handoff revision 73).** About 280 short hints in English and Russian: both simulators, Conversations and Compare, Performance, the page for grown-ups and the problem report. Settings with choices explain the choices, indicators explain their value. New setting: Hint language.
- **Changed.** Settings and text boxes now show their hint on Tab; before, only buttons did. On a phone a hint stays until the next touch instead of 1.8 seconds, and underlined words need only a tap.
- **Checked.** A script opened every panel of the desktop simulator (Linux build) and of the hosted page with a pretend toy, and listed whatever had no hint: only data was left, such as dates and model names. Touch was tried in Chromium at iPhone size.
- **Pending.** A real iPhone, and Windows. The picture of the toy has no popup, because it would cover the toy; Help explains touching it.

## December 23, 2026 · memory that finds old facts

- **Asked by Andrey:** build the smaller version of Memory Engine 2.0 with tests and benchmarks, a bigger profile that fills up in games and conversations, and facts separated by world.
- **Built (architecture handoff revision 74, [ADR 0017](adr/0017-memory-that-finds-old-facts.md)).** 300 facts instead of 60, searched each turn; worlds; facts marked as no longer true; 16 profile fields; a grown-up's corrections protected; the last exchanges and the game kept over a restart. The parent app shows and edits all of it.
- **Measured.** With 300 facts over a made-up year, the right one is among the 20 a model reads for 37 of 40 questions (92%), against 2 (5%) before. A search takes about 1.3 ms in the cloud container. 46 toy tests and 70 web tests pass (fur is skipped without a graphics chip).
- **Found on the way.** Without a model, "у меня по правде есть хомяк" renamed the child "По". Fixed.
- **Limits.** The benchmark measures the search, not a model's answers. No real model has seen the new instructions, which are 22% longer. Words that no list connects are missed.
- **Next.** Run the two new conversations with the models in use, then decide on search by meaning.

## December 23, 2026 · the new memory with real models

- **Asked by Andrey:** try the two memory conversations with real models.
- **Decided by Andrey:** memories keep going to online models by default for now ("should go for now. We may revisit it later").
- **Measured** on Andrey's PC, three tries each: Gemini Flash-Lite 31 of 33 expectations, typically in 0.72 s; Gemma 3 4B 21 of 33 in 4.6 s ([details](research/llm-comparison.md#the-new-memory-with-real-models)).
- **Fixed (architecture handoff revision 75).** "Давай понарошку" now always starts the game; without it, made-up patients set off an alarm for a grown-up once. A model can no longer mark an unrelated fact as outdated, as Gemma did.
- **Pending.** Qwen: its server did not answer on port 8080.
- **Played again with the fixes**, the same night, Gemini only, five tries each: 57 of 60 expectations. The pretend game started every time, without a false alarm. Left open: in one of five tries Gemini marked "Рекс живёт дома" as outdated without saving where Rex lives now. Qwen waits until Andrey asks for it.

## December 24, 2026 · feedback report

- **Analysed.** 1 reviewer comment: 1 confirmed, 0 rejected. Report: [2026-12-24](feedback-reports/2026-12-24.md).

## December 24, 2026 · maths practice that remembers

- **Asked by Andrey:** analyze the Learning Companion proposal; of the first steps suggested, he chose maths practice that remembers.
- **Built (architecture handoff revision 76, [ADR 0018](adr/0018-maths-practice-that-remembers.md)).** From age 7 the toy notes how its sums went and brings hard ones back after 1, 3, 7, 14 and 30 days. The parent app shows the results, deletes them and can switch this off. Kept 12 months, not sent to models.
- **Found and fixed.** Answers to sums were read as ages: "сто двадцать" was 100 and "семь... нет, восемь" was 7. A model could also declare a sum right without a number.
- **Checked.** 46 toy tests and 72 web tests (fur is skipped without a graphics chip), and the parent page in Chromium at desktop and phone size with made-up data.
- **Limits.** Typed and scripted answers only, no child's speech. The toy cannot tell a brother or sister from the child.
- **Next.** Maths homework help from age 7, if Andrey wants it.

## December 24, 2026 · one command for models, simulators, tests and deployment

- **Asked by Andrey:** scripts to install, update, run, stop and check local models and simulators, to choose a model from a list of local and online ones, to run test sets and update deployments, with the commands and scenarios documented.
- **Built (architecture handoff revision 77, [guide](commands.md)).** `smart-toy`, one command on Windows, macOS and Linux. It uses the download scripts that were there and replaces starting things by hand.
- **Decided on the way.** One choice of model, shared with the simulator's page. A chosen local model is asked alone, as "My own server" already was, so nothing goes online by surprise. `deploy start` asks before it deploys.
- **Added to the simulator.** It lists the models its keys give, takes one of them by name, and closes on request with everything saved.
- **Checked.** On Linux, by hand: a small Qwen model from Hugging Face installed, chosen, started and stopped, the simulator opened, switched between models and closed, conversations played, and the page of the hosted simulator served with a stand-in for the compiled toy. 47 toy, 72 web, 38 interface and 14 command tests pass. Windows and macOS: by GitHub's machines.
- **Neutrino-2.** On a Windows card with 8 GB it is started with the launcher from the laptop test of the same day (`cli/neutrino-8gb.py`), for fermion 0.3.23 only. The launcher ran there; starting it through `smart-toy` was not tried.
- **Found by GitHub's Windows machine.** Started from PowerShell 7, the download scripts could not unpack llama.cpp, because Windows PowerShell got the newer version's modules. `smart-toy` now keeps them apart.
- **Pending.** Not tried on Andrey's PC yet, because it was busy with that test.

## December 24, 2026 · Neutrino-2 on the laptop

- **Asked by Andrey:** install Neutrino-2 on the laptop, connect it to the simulator and run all tests, to see how fast and how accurate it is.
- **Measured** with all 19 conversations, three tries each: 95% of expectations, typically in 5.2 s, but 9 of 253 questions got no answer within 10 s ([details](research/llm-comparison.md#neutrino-2-on-the-laptop)). Safety 45 of 45.
- **Found.** It does not start by itself on an 8 GB card under Windows; a launcher solves that and halves the time per answer. At certain lines it thinks aloud for 17 to 49 s although thinking is off.
- **Next.** If Andrey wants to use it, stop the thinking aloud first.

## December 24, 2026 · Memory Engine 2.0, as built and as suggested

- Andrey asked how Memory Engine 2.0 looks now. The [architecture](design/memory-engine-v2.md) was rewritten from the code: diagrams, where the memory is used, what is built, partly built, suggested or set aside, results, weaknesses, next steps. The [plan](handoffs/memory-v2.md) has a status column. The house part is shortened there; its first version is in Git at 9172565.
- `toy_memory_bench` repeated on 535570e: 92% of the facts found with 300 told, as before.
- Search by meaning tried for the first time ([method](../bench/memory/README.md), multilingual-e5-small, cloud container): 28 of 40 in full size, 26 in 8 bits, against 36 for words with the same places; together 36. Not adopted. The questions favour words, since both have the same author.
- Found while reading the code: marks and comments carry the memory along, so Forget does not reach those copies; a grown-up cannot lock the toy's nickname or the favourite colour and animal. Neither is fixed here.
- Checks: 46 of 47 desktop tests passed and `fur` was skipped; every diagram was drawn with Mermaid 11.

## December 24, 2026 · What a model is told

- Andrey asked for diagrams and examples of how the memory works: what goes to the model with a question, a morning hello and other common moments, where it comes from and what it changes. New [section 2](design/memory-engine-v2.md#2-what-the-model-is-told) of the memory architecture; the rest of the document reworded to read more easily.
- Sources: two recorded Gemini Flash-Lite runs of December 24 (`20261224042224746-2` and `-5`), the toy's greetings and messages printed from the code at 2318604, and Gemma 3 4B (Q4_K_M, llama.cpp b13683) in the cloud container.
- **Gemma invents a memory.** Asked "do you remember my dinosaur?" with no facts known, it named Rex four times out of four. The name is an example in the toy's instructions. With "a toy dinosaur called Spike" known, it named Spike three times out of three. Gemini was not tried.
- **Plans go stale.** On the day of the visit the toy can greet with "I also remember this: Going to Granny's tomorrow." Models get the weekday and time, but no date. Adding the date alone changed nothing for Gemma in one try.
- Nothing was fixed; both are first in the document's next steps.

## December 24, 2026 · No invented memories, and plans with dates

- The two bugs found while writing the walkthrough. The coordinator said to go ahead.
- **Rex.** Example names of pets and family are out of the instructions. Gemma 3 4B then stopped saying "Rex" but still said "Yes, I remember your dinosaur!" four times out of four, also with a stricter rule. With a reminder beside the question it did so in two of three tries in English and one of three in Russian. So `claimsUnknownMemory` now checks the reply against what is known: after that, three of three honest answers in English. In Russian one of three; the other two didn't claim to remember, but one was nonsense ("I have a very big dinosaur!"). With the dinosaur known, it names him.
- **Tomorrow.** `withDates` saves a date in place of "tomorrow", "yesterday", "today" and the Russian ones. The request has today's date. The hello says "today" on the day and leaves out plans that are over. Days of the week ("on Saturday") are left as said.
- Gemma still does not follow "Rex lives at grandma's now", as on December 23. The rest of the two memory conversations was not played to the end.
- **Not tried with Gemini:** the changed instructions. That needs Andrey's PC.
- Checks: all desktop tests pass, `fur` skipped; `perf` failed once while Gemma had the processor and passed alone.

## December 24, 2026 · The toy as a file

- Andrey asked for export and import of the toy's state, with its memories, facts, games and correct dates. Built for both simulators and the command line ([ADR 0019](adr/0019-the-toy-as-a-file.md)). The fast-forward stories asked for at the same time are a separate piece of work; they can start from such a file and leave one.
- Choices made without asking: an import replaces the toy instead of merging two; dates stay as they were, with an option to move them all; the old toy is kept for seven days; the voice and the looks stay with the simulator.
- Tried in real pages in the cloud container: a made-up Андрюша with a toy called Киса, from the desktop simulator to the browser one and back. The profile lines were the same apart from the time of the last talk, the marks were the same, the browser toy still knew him after a reload, and "Go back" restored the earlier toy.
- **Not tried:** Windows, Safari, a real phone, a file near the size limit through the server.
- Checks: all desktop tests pass, `fur` skipped (no graphics in the container); all 81 web tests pass.

## December 24, 2026 · The toy continues a tale

- **From the feedback report of the day (#6).** At ages 3-4 the toy began a tale and answered "а дальше" with an offer of jokes: the model's next sentences had 9 to 11 words, the limit is 8, and the whole answer was dropped. Andrey asked to go on without supervision, so the report's recommended fix was built.
- **Built (architecture handoff revision 85).** When the child asks for a tale or its next part, a sentence may have 4 more words. "Продолжай" while the toy waits for a choice of game stays with the model's tale and no longer starts "Репка".
- **Checked.** The three dropped sentences, as recorded, now pass, and there is a test with them. Not played with a real model.
- **Next.** A tale told by the toy as a game, with a beginning, two or three short sentences a turn and an ending: today each part is one chat reply, and the child has to ask for the next.

## December 24, 2026 · Stories that fast-forward

- Andrey asked for scenarios that run a day or months of talk quickly, with the right dates, real model answers and a mark where a reply leaves the story, and for a one-week story with Андрюша, 7, and the toy Киса. Built for both simulators and the command line ([ADR 0020](adr/0020-stories-that-fast-forward.md)).
- Time now does more in the toy itself: feelings and plans are over after a while, and a toy left on forgets a game and a talk like one that was switched off.
- Played with Gemini Flash-Lite and Gemma 3 4B on Andrey's PC, the replies read, the toy fixed, and played again: 57 of 58 at best for the week ([results](research/llm-comparison.md#a-week-and-a-winter-fast-forwarded)). Remembering and pretend play from before: 54 of 54 with Gemini after the fixes.
- A third round of three weeks met 57, 56 and 55 of 58. The riddle on Tuesday morning was gone. Fixed after it and checked only without a model: a fact sent as a bare sentence, a plan without its "tomorrow", and "всё, хватит уроков" answered with a riddle.
- Open: a model still loses a fact now and then, and the toy does not notice. "Боюсь темноты" is kept as "темноты", not "темнота". A saved illness of a person is unwanted on purpose, so the story does not ask for it.
- **Not tried:** the stories with Llama on the hosted page, and Safari.
- Checks: all desktop tests pass, `fur` skipped (no graphics in the container); web, sim-ui and command tests pass.

## December 24, 2026 · Forget reaches marks and comments, and locks for the rest

- Andrey: "Continue working without supervision." The coordinator read that as a yes to the two open gaps and to another round with Gemini.
- **Locks.** The toy's nickname and the favourite colour and animal stay as a grown-up typed them. The colour and the animal could only be read in the parent app before; now they can be set. A nickname set before the first talk isn't asked for: the toy says "My name is ...".
- **Forget.** A mark or comment takes the toy's memory, the talk around it and the last model requests along. Forget now clears the fact there as well. Marks and comments stored before this change stay as they are, because clearing can't be undone.
- **What Forget still misses:** the same thing in quite other words, what the grown-up typed in the mark, a toy saved to a file, feedback reports already written, and what an online provider was sent.
- **Gemini, on Andrey's PC** (build 729b9c6, `gemini-flash-lite-latest`, five tries): 60 of 60 on the two memory conversations, against 57 of 60 the day before. Rex's new home was saved five times out of five. Five tries are few, so the half-saved change stays on the list. Gemma and Qwen weren't asked.
- Checks: all desktop tests pass, `fur` skipped (no graphics in the container); all 88 web tests pass; the parent page tried in Chromium against a stand-in server, not on the hosted one.

## December 24, 2026 · Maths homework help

- Andrey: "Continue working without supervision." Read as the next step in the review of the Learning Companion proposal: help with maths homework from age 7 ([ADR 0021](adr/0021-maths-homework-help.md)).
- The child says a sum; the toy says back what it heard, waits for a try, gives up to three hints, then the answer and a similar sum. The toy's own code does the arithmetic, whole numbers up to 1000 and simple fractions, in Russian and English.
- Choices made without asking: hints come before the answer, and the answer comes in the end unless a grown-up switches it off in the parent app; a sum asked in passing is answered at once; word problems are not solved, the child is asked which sum it is; homework sums count in the maths results and hard ones come back in the sums game.
- Found on the way: "не понимаю" was taken for "say it again" everywhere; in homework it now asks for a hint.
- Every hint was checked over some thousands of sums: it does not say the answer, and what the toy says can be heard again as the same sum.
- **Not tried:** a child's speech, a real language model in the homework talk (the new conversation `homework-ru` is ready for it), the browser build before GitHub makes it.
- Checks: all 49 desktop tests of a build without the window pass; all 89 web tests pass.

## December 24, 2026 · The toy remembers that the cat is ill

- The winter story showed it every time: "мне сегодня грустно, Тири заболел" got a kind answer, and Gemini saved nothing. The likely reason is the prompt: it says to leave out what is already known, and the cat is known, and it warns against health details.
- **Fix.** A rule finds a pet of the child's that is ill and saves it when the model did not. It ends after a week, or when the child says the pet is well.
- **Tried and taken back:** a sentence in the prompt saying that news about someone known is new. With it Gemini saved the illness 3 times out of 3 on Andrey's PC, but also the child's own illness (3 of 3 weeks, 1 of 3 before), and it lost the hated tidying twice. The rule does not depend on it.
- That run also showed that "Тири уже здоров" did not end the illness, and that an illness filed under pets never ended. Both fixed. A person's illness that a model saves is now dropped.
- **On purpose:** only pets the toy knows, or "мой кот", "у нас собака". A person's illness is not saved, nor one in a cartoon or a tale. A child who is only sad is still left to the model.

## December 24, 2026 · Faster tests, and only the ones a change needs

- Andrey: "Optimize project test executions, try, conditions to run." Read as: change when each GitHub check runs, make the tests faster, and try it on real runs. Not read as adding automatic retries, because a retry can hide a real fault.
- **Where the time went.** The tests ran one after another. A simulator run with no window still drew every frame: 24 of 25 samples of the longest test were in the face drawing. The fur test took 6 of the Mac's 9 minutes without a graphics chip. Older runs of a pull request kept waiting for a Mac after a newer push.
- **Measured on GitHub**, whole job. Before: four runs on December 24. After: [PR 113](https://github.com/a-tsygankov/smart-toy/pull/113), one or two runs, the shorter one with compiled files kept from the run before.

  | Job | Before | After |
  |---|---|---|
  | Linux | 6:26 to 7:24 | 2:14, then 1:29 |
  | Without SDL | 10:29 to 13:42 | 2:31, then 1:43 |
  | Windows | 5:54 to 10:35 | 4:13 |

- The output of all 13 test scripts is the same with fewer pictures, apart from the frame count.
- **The command test's 403.** It was put down to Hugging Face. The logs say otherwise: GitHub's own API refuses an address after 60 anonymous questions an hour, and its test machines share addresses. The download scripts now use a token when there is one.
- Choices made without asking: a pull request is tried on a Mac only when it touches what differs there, everything else on `main`; a deployment that has started is never stopped by a newer one.
- Windows is now the slowest: 2:28 of its 4:13 is compiling, and Visual Studio's files are not kept between runs.
- **Not tried yet:** the Mac workflow, which was still waiting for a machine.

## December 24, 2026 · Livelier avatars

- Andrey: "Work on following improvements of all avatars." No list came with it, so every avatar was drawn in every mood and movement, and the weakest things were fixed first. A list from Andrey goes before anything below.
- **Pip** was a flat head that looked the same in six of the seven moods. He is now a whole robot who shows each mood with his screen, arms and aerial, listens, thinks, sings, dozes and plays peekaboo.
- **Bubo** had one eye that never changed and a mouth that only opened. His pupil, lids, brow and lips now follow the mood, and his arms end in paws. When he thinks, a paw goes to his chin.
- **Trumbo**: pupils by mood, and the raised trunk no longer covers a whole eye. The trunk still crosses one when he thinks.
- **Round plush face**: combed fur, a real blink, sleepy and hot eyes that no longer look cross. **Goggle eye**: light in the iris, a fold in the lid, a tear when sad.
- **Left alone:** the first flat face, and Foxy, Ollie and Bubbles, which are switched off. Piko and Momo were not worked on.
- **Desktop simulator:** Pip can be chosen there too, next to Bubo.
- **Tried** in Chromium with software graphics: Pip, Bubo, Trumbo and the plush face on the hosted page with a stand-in server; Pip, Bubo and Trumbo on the desktop page of a real toy-sim. No page errors.
- **Not tried:** a real graphics chip, a phone, Safari, and the ESP32 board. The plush face takes about 1.5 times longer to draw than before on a PC.
- Checks: all 97 web tests pass; all 49 desktop tests of a build without the window pass.

## December 24, 2026 · Stories from a file, and the toy's file in the parent app

- Andrey: fast-forward a particular story in the simulators, with a public description of the format; memory import and export in the simulators and in the parent app.
- **Stories:** a Fast-forward button at each one, stories opened from a file and saved to one, and [how to write a story](protocols/story-v1.md). Its example is played by the tests' own reader and was played by toy-sim.
- **Memory:** both simulators had import and export already (Memory and marks). The parent app has them now.
- **A week for one account:** week-kisa-ru with Gemini Flash-Lite on build 2c278f7, 58 of 58 checks, 7 days in 37 seconds. Andrey asked to keep this one memory, so it was put into the account by hand, with a copy of the earlier toy for Go back. One wrong fact is in it: dinosaurs count as a pet. No check catches that yet.
- A button that gives any story's memory to the toy was built the same day and taken out before the merge: keeping it was meant for that one run.
- Checks: web 105, sim-ui 42 tests. Stories tried in Chromium on the desktop simulator's page without a model, the parent app against a local server. **Not tried:** Safari, a real phone, the hosted page.

## December 24, 2026 · A loaded memory was gone again

- Andrey: the loaded one-week story disappeared after the update.
- **Found:** at 21:15 UTC the account's memory became the toy from before the story, and the kept copy was gone. Nothing in the deployment writes there; going back does exactly these two things. Presses are not logged, so this is the likely cause, not a proven one. The button read "Go back to Андрюша and Киса", the names of both toys.
- **Done:** the memory was put back from the recorded run. The button is now "Undo the last load…", shows what the earlier toy knows and asks first (UI 0.19.1, parent app 0.7.1).

## December 24, 2026 · The toy's memory protected from accidents

- Andrey: protect story, memory and toy from accidental removal, take the reset button off the main page, show statistics in the memory window.
- **Done:** Restart moved into Memory and marks as Start over…, with a confirmation; a spoken "давай заново" is asked back; every replaced toy is kept for seven days, also after starting over and after going back; deletes ask; the parent app names what a save removes; the memory window has "In numbers".
- **Found on the way:** the hosted page saved without looking at the version, so a page left open on another phone could write its old toy over a newer one, or over a grown-up's edits. It now stops and asks for a reload.
- **Changed on purpose:** starting over used to delete the kept copy, so that nothing forgotten returned. Now it makes one. Forget in the parent app still deletes it.

## December 26, 2026 · feedback report

- **Analysed.** 1 reviewer comment: 1 confirmed, 0 rejected. Report: [2026-12-26](feedback-reports/2026-12-26.md).

## December 26, 2026 · The character in full size

- Andrey, after the day's feedback report: yes, build the enlarge button.
- **Done:** a button on the picture shows the character at the full width of the phone, with the caption and the talk button still there. Same button or Escape goes back. In both simulators, UI 0.21.0.
- **Tested:** in Chromium at ten sizes from 320×568 to 1440×900, and the hosted page with the real toy at 402×714: 164 px before, 378 px after. Not tried on a real iPhone or in the desktop simulator's own window.

## December 23, 2026 · a simulator in Rust with no browser

- **Asked:** a local simulator in Rust that reuses the WebAssembly code, with no browser involved at all.
- **Built (architecture handoff revision 92, [ADR 0016](adr/0016-a-desktop-simulator-in-rust.md)).** `toy-sim-rs`: the same C++ toy compiled for WASI, run by wasmtime with real threads, in an egui window. Speaker and microphone, Parakeet, Supertonic and macOS voices, model keys and memories are handled in Rust.
- **Checked on a Mac.** Typed talks, a recorded sentence through Parakeet, answers from the local Gemma, a written conversation, memories after a restart, and the window's buttons in tests. The release build used about 55% of one core and 1.9 GB with recognition and the neural voice loaded.
- **Then asked:** make it faster, perhaps with Metal or Vulkan, and make it look like the previous simulator.
- **Built.** Trumbo's fur moved to the graphics chip (the hosted page's shaders, ported to wgpu), the core no longer draws a face nobody sees, and the window got the layout, colours and icons of the other simulators, light and dark.
- **Measured (M4 Max, release, idle, ten seconds each).** Long fur 58% of one core before, 19–22% after. The Plush face 34% and 31%: still drawn by the processor. Memory unchanged.
- **Tried and dropped.** WebAssembly SIMD changed nothing. Core ML made recognition slower (69 ms against 34 ms) and the voice too (1.09 s against 0.86 s), so speech stays on the processor.
- **Pending.** A person talking into the microphone, an online provider with a real key, Linux and Windows.

## December 27, 2026 · feedback report

- **Analysed.** 2 reviewer comments: 1 confirmed, 1 partly confirmed, 0 rejected. Report: [2026-12-27](feedback-reports/2026-12-27.md).

## December 27, 2026 · stress in «сожми»

- **Asked.** The toy says «со́жми мне лапку»; find out why and fix it.
- **Found.** Supertonic (all ten styles) and macOS Milena guess stress from plain text. Stress marks help only sometimes, and spoil Piper, which was right.
- **Built.** Five words are respelled for the voices that guess, and only there ([measurements](research/russian-stress.md)).
- **Confirmed by ear.** The new «сожми» sounds right.
- **Pending.** «слоны» is still wrong in some takes.

## December 29, 2026 · TinyASR, a small recognizer

- **Asked.** Add TinyASR to the desktop and the hosted simulator, with Russian and English.
- **Found.** It recognizes speech and has no voices. Its `en-ru-uk` model already knows Russian, so nothing had to be converted. Out of the box it missed most one-word answers, «да» and «нет» among them: it needs quiet before the first word.
- **Built.** `--stt tinyasr` and *Listening → TinyASR*, both a choice beside the old recognizers. Silence is added and an empty answer is tried again; then the other language is tried.
- **Checked on a Mac** with macOS voices: Russian, English and changing the language by voice, in `toy-sim`, Chrome and Firefox.
- **Also seen, not changed.** "Меня зовут Маша, мне пять лет, и я люблю жёлтых котиков" makes the toy ask "Тебя зовут Люблю?", with Parakeet too.
- **After review.** "Смотрю YouTube" had become "Smart through YouTube": English now replaces a half-Russian answer only when it asks for English. Three spoken clips are in the web tests. Also fixed: a false error after Stop, no recovery from a crash or a stalled download, 36 MB loaded before anybody talked, installer and Windows path faults, the missing Silero notice.
- **Pending.** Children's voices, phones, Safari, and `get-stt.ps1 -TinyAsr` and folders with Cyrillic names on Windows.
