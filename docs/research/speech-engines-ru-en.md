# Compact Russian and English speech engines

December 14, 2026. Speech recognition (STT), speech synthesis (TTS), wake word and voice activity detection (VAD) that run offline on the three targets in [ADR 0001](../adr/0001-hardware-abstraction-layer.md) and [ADR 0002](../adr/0002-toy-simulator.md): the desktop simulator (Windows/Linux x86-64), the ESP32-S3 toy board, and an Arm Linux board (Pi Zero 2 W up to Pi 5 / RK3566 / A733). This is source and model-card research. The only measurements on our hardware are the English ones in [bench/voice-eval](../../bench/voice-eval/README.md); every other speed figure is the publisher's, on the publisher's machine and clip, so it ranks engines roughly but does not predict our latency.

Builds on [software research](software.md) (whisper.cpp, Vosk, Piper, Silero, ESP-SR, Yandex) and the [voice bench](../../bench/voice-eval/README.md) (Oído v2b + tiny-voca on the S3). Not repeated here.

## Summary

- **One runtime for the simulator, the house and any Arm board: [sherpa-onnx](https://k2-fsa.github.io/sherpa/onnx/)** (Apache-2.0, C/C++ API, Windows, Linux x86-64 and arm64). It runs every RU/EN model recommended below: streaming Zipformer, T-one, GigaAM, Parakeet, Whisper, Moonshine, Piper/VITS, Kokoro, Pocket TTS, Silero VAD and keyword spotting. Swapping a model is a config change, so the brain can sit behind one `Stt`/`Tts` interface and the same code runs on the PC and on a Pi.
- **Russian recognition has moved since November.** [GigaAM v3](https://huggingface.co/ai-sage/GigaAM-v3) (Sber, MIT) and [T-one](https://huggingface.co/t-tech/T-one) (T-Bank, Apache-2.0, streaming) are both open and far better on Russian than multilingual Whisper. [Parakeet TDT 0.6B v3](https://csukuangfj.github.io/sherpa/onnx/pretrained_models/offline-transducer/nemo-transducer-models.html) (NVIDIA, CC-BY-4.0) is the only compact single model that does both Russian and English well.
- **Russian TTS has three permissive, CPU-friendly choices:** Piper voices, Vosk-TTS and [Supertonic 3](https://huggingface.co/popsi2/supertonic-3) (31 languages incl. ru/en). Silero v5 is the best-sounding Russian voice but needs PyTorch and its licence must be checked before any distribution.
- **The ESP32-S3 cannot do Russian speech on its own.** No open-vocabulary Russian ASR or neural Russian TTS fits next to the toy firmware; ESP-SR MultiNet commands are Chinese/English only. What does run on the chip: a Russian **wake word** (ESP-SR WakeNet10 `wn10_ru_privetesp`, or a custom microWakeWord model), VAD, pre-rendered voice clips, and robotic eSpeak-NG as a last resort. This confirms the thin-client plan in the [architecture handoff](../handoffs/architecture.md).

## Targets

| Target | Budget that matters | What it can run |
|---|---|---|
| **Simulator / house** (Windows or Linux PC) | Effectively unlimited | Any model below, including 600 MB+ offline models and a second-pass rescoring |
| **Arm Linux, 2–8 GB** (Pi 5, Radxa ZERO 3W, Orange Pi Zero 3W) | 1–4 cores worth of real-time budget, a few hundred MB of model | Streaming Zipformer/T-one/Moonshine, Piper, Silero VAD, a wake word; Parakeet or GigaAM as an offline pass on a Pi 5 class board |
| **Arm Linux, 512 MB** (Pi Zero 2 W) | ~300 MB free RAM, 4 × A53 | Vosk small models (40–45 MB), Piper low/medium, RHVoice. Commands and short answers, not open conversation |
| **ESP32-S3** (XIAO: 8 MB PSRAM, 8 MB flash; Waveshare: 16 MB flash) | Measured 6–44 KB internal SRAM free with speech loaded; flash full at 7.2 MB of ASR | Wake word, VAD, AEC/AFE, cached clips. English-only open ASR + TTS only on the 16 MB board (bench) |

## Speech recognition

| Engine / model | Languages | Mode | Size | Speed reported by the source | Licence | Sim | Arm Linux | ESP32-S3 |
|---|---|---|---|---|---|---|---|---|
| [Vosk small streaming RU](https://huggingface.co/alphacep/vosk-model-small-streaming-ru) (Zipformer2, v0.54) | ru | streaming | small (not stated) | not stated; Common Voice ru WER 11.3 | Apache-2.0 | ✓ | ✓ best fit | ✗ |
| [T-one](https://huggingface.co/t-tech/T-one) (T-Bank) | ru | streaming, 300 ms chunks | 71.7 M params, 138 MB ONNX | RTF 0.32 on one thread ([sherpa-onnx page](https://csukuangfj.github.io/sherpa/onnx/pretrained_models/online-ctc/t-one-ctc-models.html)); CV19 WER 5.3 | Apache-2.0 | ✓ | ✓ | ✗ |
| [GigaAM v3](https://huggingface.co/ai-sage/GigaAM-v3) CTC / RNNT / e2e (Sber) | ru | offline | 220–240 M params; int8 encoder 305 MB ([ONNX export](https://huggingface.co/Dimitrius174/gigaam-v3-onnx-ru)) | RTF 0.03 int8 on a desktop CPU; avg WER 8.4–9.2 vs 25.1 for Whisper on Sber's set. e2e variants add punctuation | MIT | ✓ best RU | Pi 5 only | ✗ |
| [Parakeet TDT 0.6B v3](https://csukuangfj.github.io/sherpa/onnx/pretrained_models/offline-transducer/nemo-transducer-models.html) (NVIDIA) | 25 European incl. ru, en | offline | int8 encoder 622 MB | RTF 0.028–0.33 on 2 threads (sherpa-onnx test) | CC-BY-4.0 | ✓ best RU+EN in one model | 4 GB+ Pi 5 only | ✗ |
| [Vosk small RU 0.22 / small EN 0.15](https://alphacephei.com/vosk/models) (Kaldi) | ru / en (separate) | streaming, grammar mode | 45 MB / 40 MB | runs on Pi Zero class; RU WER 11.8–32 depending on set | Apache-2.0 | ✓ | ✓ incl. Zero 2 W | ✗ |
| [whisper.cpp](https://github.com/ggml-org/whisper.cpp) multilingual tiny/base/small | 99 incl. ru, en, auto language ID | offline (30 s window) | 75 / 142 / 466 MB fp16 | Pi 5: tiny 5.9 s, small 10.4 s latency ([Moonshine benchmark](https://www.mintlify.com/moonshine-ai/moonshine/models/benchmarks)); base RTF 0.34–0.55 on a Pi CM5 ([report](https://hashnode-hub.vercel.app/posts/68262037cbfffe5887227bb0)) | MIT | ✓ | slow | ✗ |
| [Moonshine](https://www.mintlify.com/moonshine-ai/moonshine/models/available-models) Tiny/Small Streaming | **en only** (also ar, es, ja, ko, uk, vi, zh; no ru) | streaming | 34 M / 123 M params | Pi 5 latency 237 / 527 ms | MIT (EN); check other languages | ✓ EN | ✓ EN | ✗ |
| [Oído v2](https://github.com/lokutor-ai/oido/wiki) (Lokutor) | **en, es only** | streaming | 8.3–14 MB | measured on our S3: RTF 0.79–0.84 ([bench](../../bench/voice-eval/README.md)) | code GPL-3; weights CC-BY / CC-BY-SA per the wiki (the bench recorded NC: recheck the pinned commit); commercial licence offered | ✓ | ✓ | ✓ EN only, 16 MB flash |
| [ESP-SR MultiNet7](https://raw.githubusercontent.com/espressif/esp-sr/HEAD/README.md) | zh, en commands | fixed command list | — | — | Espressif licence, Espressif chips only | ✗ | ✗ | EN commands only, **no ru** |
| [Picovoice Cheetah / Leopard](https://picovoice.ai/blog/speech-to-text-languages) | en, fr, de, it, pt, es; **no ru** | streaming / offline | — | — | free tier is evaluation only; Foundation ~$6,000/yr ([summary](https://www.activepieces.com/blog/picovoice-pricing-2026-free-foundation-enterprise)) | — | — | ✗ |

Notes:
- **Picking the language.** No small streaming model does both languages. Either run the language the parent profile selects (simplest, deterministic), run RU and EN streaming models side by side and keep the higher-confidence result (doubles CPU), or run Parakeet v3 / Whisper after end-of-speech on the house, which handle both.
- **T-one is trained on 8 kHz telephony.** It decodes 16 kHz input, but the toy's mic and children's voices are far from its training data. Benchmark before trusting the 5.3 % WER.
- **The 2024 GigaAM sherpa-onnx export is non-commercial;** the v2 (2025) and v3 releases are MIT.
- None of these were trained on preschool speech. Published adult WERs do not predict a three-year-old (see the toddler study in [software research](software.md)).

## Speech synthesis

| Engine / voice | Languages | Size | Speed reported by the source | Licence | Sim | Arm Linux | ESP32-S3 |
|---|---|---|---|---|---|---|---|
| [Piper](https://github.com/OHF-Voice/piper1-gpl) voices (VITS, ONNX) | ru: denis, dmitri, irina, ruslan ([list](https://huggingface.co/rhasspy/piper-voices/tree/v1.0.0/ru/ru_RU)); many en | ~20–75 MB per voice (253 MB for all four ru) | designed for Pi 4 real time; no Pi figures published | engine `piper1-gpl` is GPL-3 (sherpa-onnx runs the same ONNX under Apache-2.0); **each voice has its own dataset terms** (ruslan CC BY-NC-SA, irina unknown) | ✓ | ✓ incl. Zero 2 W (low/medium) | ✗ |
| [Vosk-TTS](https://huggingface.co/alphacep/vosk-tts-ru-multi) ru multi 0.7–0.9 | ru, 5 voices (3 f, 2 m) | not stated | not stated | Apache-2.0 | ✓ | ✓ (to measure) | ✗ |
| [Supertonic 3](https://huggingface.co/popsi2/supertonic-3) (Supertone) | 31 incl. ru, en | ~99 M params | RTF 0.3 on an e-reader; Pi demo shown | weights OpenRAIL-M, code MIT. **Upstream repo archived** | ✓ | ✓ Pi 5 | ✗ |
| [Kokoro-ru](https://huggingface.co/zaakirio/kokoro-ru) (port of Kokoro-82M) | ru (16 speakers); en via original Kokoro | 82 M params, 138 MB q8 | 9.8× real time on a laptop CPU, 2.4 GB peak RAM; round-trip WER 2.5 % vs Piper 4.4 % | weights OpenRAIL, code Apache-2.0 | ✓ | Pi 5 (RAM heavy) | ✗ |
| [Silero v5](https://github.com/snakers4/silero-models/releases) (`v5_ru`, `v5_cis_base`) | ru + 19 CIS languages; **no en in v5** (v2 `lj` only) | 87 MB | RTF ~0.04 on CPU ([wrapper card](https://huggingface.co/Dimitrius174/silero-v5-tts-ru)); 48 kHz, homograph handling | historically CC BY-NC 4.0 for models; v5.4 changed the pip licence, terms not confirmed. PyTorch only | ✓ best RU quality | heavy (PyTorch) | ✗ |
| [RHVoice](https://www.github.com/RHVoice/RHVoice) | ru (Anna, Elena, Irina, Aleksandr…), en, uk, others | a few MB per voice | very light, runs on any Pi | engine GPL-2; voice licences vary | ✓ | ✓ incl. Zero 2 W | ✗ (no port) |
| [eSpeak-NG](https://pschatzmann.github.io/arduino-espeak-ng) | 100+ incl. ru, en | ~1.5 MB program on ESP32 | instant; robotic | GPL-3 | ✓ | ✓ | ✓ fallback only |
| [Kitten TTS 2](https://huggingface.co/KittenML/kitten-tts-2) | 20 incl. ru; which small variant has ru is unconfirmed | Pico 7 M (~4 MB/lang), Nano 17 M, Mini 82 M | Pico faster than real time on one phone thread, 40–50 MB RAM | Stellon Labs Community Licence: free below $1 M revenue/funding, attribution | ✓ | ✓ (to verify ru) | not ported |
| [Pocket TTS](https://raw.githubusercontent.com/kyutai-labs/pocket-tts/main/README.md) (Kyutai) | en, fr, de, pt, it, es, nl; **no ru** | 100 M (en down to 1.9 M) | ~200 ms first chunk, 2.3–6× real time on CPU | see model card | EN only | EN only | ✗ |
| tiny-voca / sanoTTS / Ito / Leokani | **en only** | 4.5 M / 0.6 M / 3.3 M / 7 M | tiny-voca measured on our S3: RTF ~1.4 | tiny-voca Apache-2.0; others NC | ✓ | ✓ | ✓ EN only ([bench](../../bench/voice-eval/README.md)) |

Notes:
- **Character voice first, engine second.** The toy speaks as one character in both languages. Piper and Vosk-TTS have separate RU and EN speakers, so the toy would sound like two people. Supertonic 3, Kokoro and Kitten Mini are multilingual and can keep one timbre across languages; audition them first for that reason.
- **Russian stress and homographs** (за́мок / замо́к) are the main quality problem. Silero v5 and Kokoro-ru handle them explicitly; Piper relies on eSpeak-NG phonemes. Store stress marks for names in the profile (the [software research](software.md) already asks for pronunciation hints). Words the raw-text voices get wrong are respelled for them: [Russian stress](russian-stress.md).
- **Cached clips** cover the ESP32 offline case: greetings, songs and repairs rendered on the house with the chosen voice and stored in flash or on the SD card.

## Wake word, keyword spotting and VAD

Squeeze-to-talk stays first; the wake word is phase 2 behind a parent toggle ([architecture handoff](../handoffs/architecture.md) §3).

| Engine | Russian | Size / target | Licence | Notes |
|---|---|---|---|---|
| [ESP-SR WakeNet10](https://raw.githubusercontent.com/espressif/esp-sr/HEAD/README.md) | ✓ `wn10_ru_privetesp` ("Привет ESP") | ESP32, S3, P4, C3/C5/C6 | Espressif chips only | Russian pipeline for custom words is "planned"; a custom name needs Espressif's service |
| [microWakeWord](https://esphome.io/components/micro_wake_word/) | custom; community [«Ирина»](https://huggingface.co/droman42/microwakeword-irina-ru) model: 16/16 real takes, ~1–3.5 false accepts/hour | int8 TFLite, ESP32-S3 (ESPHome) or Linux (`pymicro-wakeword`) | framework Apache-2.0; that model CC BY-NC-SA | Trained from Piper/Silero/Vosk-TTS voices. The same recipe gives the toy its own name in both languages |
| [openWakeWord](https://github.com/dscripka/openWakeWord) | custom (synthetic training) | Linux / Pi | Apache-2.0 code; check pretrained model terms | Heavier than microWakeWord; host or Pi only |
| [Porcupine](https://github.com/Picovoice/porcupine) | ✓ ([Russian library](https://www.arduinolibraries.info/libraries/porcupine_ru)) | Linux, Pi, Cortex-M; no ESP32 SDK | commercial; free tier evaluation only | Best accuracy claims, but cost and account keys |
| sherpa-onnx keyword spotting | no Russian model published | host, Pi | Apache-2.0 | open-vocabulary; could be trained on Russian |
| [Silero VAD](https://github.com/snakers4/silero-vad) / ESP-SR VADNet / WebRTC VAD | language-independent | ~2 MB ONNX / on-chip | MIT / Espressif / BSD | Use ESP-SR VAD on the toy and Silero VAD on the brain for end-of-speech |

## Recommendation per target

**Simulator and Ubuntu house (same code via sherpa-onnx).**
- STT: **Parakeet TDT 0.6B v3 int8** after VAD end-of-speech; one model for both languages. Run **GigaAM v3 e2e-RNNT** for Russian when the profile is Russian-only (best RU accuracy, MIT, punctuated output). Keep whisper.cpp base as the reference already named in the handoff.
- TTS: audition **Supertonic 3**, **Kokoro-ru + Kokoro EN**, **Piper** (irina/dmitri + an EN voice) and **Silero v5** on the same toy lines through the toy speaker. Ship a permissive one; keep Silero only if its terms allow.
- VAD: Silero VAD. Wake word in the simulator: microWakeWord via `pymicro-wakeword`, so the model is the one the ESP32 will run.

**Arm Linux board inside the toy (Pi 5 / Orange Pi Zero 3W, 2–4 GB).**
- STT: streaming **Vosk small streaming RU (Zipformer)** or **T-one** for Russian, **Moonshine Tiny Streaming** for English (237 ms on a Pi 5), selected by profile. Parakeet v3 as an optional second pass on 4 GB boards.
- TTS: **Piper** medium voices first (lightest proven path), Supertonic 3 if it holds real time on the board.
- Wake word: microWakeWord; VAD: Silero VAD.

**Pi Zero 2 W (512 MB).** Vosk small RU/EN in grammar mode for game commands (yes/no, colours, names), Piper low or RHVoice, everything else on the house. Matches the handoff's rejection of the Zero as a conversational brain.

**ESP32-S3 (XIAO).** No Russian speech on the chip. Keep the thin client: ESP-SR AFE + VAD, an optional wake word (WakeNet10 Russian, or a microWakeWord model of the toy's name), cached clips for offline greetings and songs, eSpeak-NG only for a "the house is down" line. The English-only Oído + tiny-voca bench needs 16 MB flash and does not fit the XIAO's 8 MB with the toy firmware.

## Architecture fit

Under ADR 0001 speech is a brain function behind P01, not part of the toy core. Concretely:
- The brain defines `Stt` (streaming `accept(pcm)` / `finalize()` → text, language, confidence) and `Tts` (`synthesize(text, lang, voice)` → PCM chunks) interfaces, with a sherpa-onnx implementation. The simulator's mock brain and the real house use the same implementation.
- The toy core only sees `turn.*` and `reply.*` frames. A wake word or VAD on the ESP32 is a HAL `Mic` feature that starts a turn, exactly like a squeeze.
- Language is a profile field sent with the turn, so the brain picks models without guessing.

## Next measurements

1. In the simulator, build a sherpa-onnx brain with Parakeet v3, GigaAM v3, T-one and Vosk streaming RU. Score 30 adult RU and 30 EN utterances recorded at toy distance (the [bench](../../bench/voice-eval/README.md) already asks for these): WER, time from end of speech to text, peak RSS.
2. Render the same 10 toy lines (5 RU, 5 EN, with names and homographs) in Supertonic 3, Kokoro, Piper, Vosk-TTS and Silero v5; blind-listen through the Adafruit 3351 speaker; record time to first audio.
3. Repeat the winners on a Pi 5 and, if bought, an Orange Pi Zero 3W, with `vcgencmd get_throttled` / temperatures logged.
4. Train a microWakeWord model for the toy's name (RU and EN pronunciations) and measure false accepts per hour on a day of household audio before enabling it.
5. Write down each chosen model's exact file, commit and licence (engine, weights and training data) before anything leaves the bench.
