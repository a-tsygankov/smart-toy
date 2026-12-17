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
