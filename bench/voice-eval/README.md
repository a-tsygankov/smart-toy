# On-device voice evaluation: Waveshare ESP32-S3-Touch-AMOLED-1.75

A test app that does English speech recognition and speech synthesis on the board itself, with no network.
It is a measurement rig, not a toy feature: it shows what the current small open models can do on this chip.

- **Screen:** one round **Listen** button. While listening, **Answer** (respond now) and **Stop** (back to idle).
- **Reply:** the device answers when it hears a pause (800 ms of silence by default). The reply is "I heard: …",
  plus a canned line from Kitty, the toy cat, for a few prompts. The lines are matched on keywords
  ([reply.c](firmware/main/reply.c)), so a reply still fires when the recognizer drops or swaps a short word
  ("how i" for "how are you"). `tools/host/test_reply.c` checks the matching on the Mac.
  There is no on-device language model, so this tests the ears and the voice,
  not conversation.

Measured on 4 December 2026 on one board: ESP32-S3 rev v0.2, N16R8, ESP-IDF 5.5.6, BSP
`waveshare/esp32_s3_touch_amoled_1_75` 3.0.1. Source revision: branch `anapsix/esp32-voice-app-eval-115149` on
top of `bf92c40`. The engine commits are pinned in [fetch_deps.sh](fetch_deps.sh).

## Result

| | Measured | Notes |
|---|---|---|
| **Speech recognition** | Oído v2b streaming (5.9 MB int4) + GRU LM, beam 2 / top-k 3 | open vocabulary, English |
| ASR speed | RTF 0.79–0.84 (0.74–0.83 with sanoTTS) | upstream reports 0.54 on a bare DevKit. Here only 0.34 of 5.8 MB of weights fit in PSRAM next to tiny-voca, so the rest streams from flash |
| ASR latency | 199–202 ms of compute after end of speech, on top of the 800 ms pause | the **Answer** button skips the pause |
| **Speech synthesis** | **tiny-voca F2** (female) int8, 24 kHz, dizione phonemizer on chip | chosen by ear from seven female voices (see **Voice choice**). Apache-2.0 |
| TTS speed | RTF 1.37–1.43 while speaking; phonemizing 8–30 ms per sentence | slower than real time, as upstream reports (~1.33). Replies play sentence by sentence with a pause between |
| TTS first audio | 0.99 s for a reply starting "Hello!" | grows with the first sentence's length (about 1.4 × its duration) |
| **Loopback** (TTS → 16 kHz → ASR, 8 phrases, 58 words) | **WER 0.086** (5 errors) | 4 of the 5 are word splits ("to day", "to morrow"). sanoTTS scored 0.31 |
| Live mic, speech from a laptop speaker | 1 of 2 phrases right ("what is the weather like to day"); the other was garbled | too few trials to quote a WER. Needs people speaking at toy distance |
| Live mic, a person speaking to the board | 0 of 3 short questions right, 6 word errors in 10 words: "what's your name" → "what's your mean", "how are you" → "how i", "how are you doing" → "i am how you doing" | reply starts 1.6–2.2 s after **Answer**. One take hit full scale (30 dB mic gain). Too few trials to quote a WER |
| Speaker playback | **not heard**: no speaker is attached to the MX1.25 connector | I2S runs at the right rate with no errors. Listen to the recordings instead |

Verdict: both directions work on the chip. The tiny-voca voice is far more intelligible than sanoTTS (loopback WER 0.086
against 0.31) but synthesizes slower than real time, so longer replies pause between sentences.
ASR on the toy's own mic is unproven: one good phrase out of two from a laptop speaker.
Before deciding on these models, record 20 to 30 real utterances at toy distance (see **Recordings**) and score them.
Both model families are **non-commercial** (CC BY-NC-SA 4.0), which matters for anything beyond a prototype.

## Voice choice

Seven female voices were rendered on the Mac on the same three toy sentences, at normal and +20 % pitch: the sanoTTS
voice the board used first, sanoTTS heart, heart-nano, amy and hfc, tiny-voca F2 and Ito. tiny-voca F2 was preferred.
The page with all of them is `recordings/voice-options-female/compare.html` (git-ignored). For the test the toy is a cat
called Kitty, and the canned replies speak as her.

Fitting tiny-voca next to Oído:
- **Flash.** Its phonemizer data (5.4 MB, mostly a 3.4 MB lexicon) did not fit. `tools/host/trim_lexicon.sh` drops the
  lexicon entries the phonemizer's unknown-word model already pronounces the same way and keeps the 5,000 most frequent
  English words: 475 KB. All 125k lexicon words and the test sentences give the same phonemes as the full lexicon;
  646 of 31,868 common words outside the lexicon (2 %) come out differently.
  The common-word lists come from [wordfreq](https://github.com/rspeer/wordfreq) (data CC BY-SA 4.0):
  `tools/host/lexicon_words.txt` is its top English words, used only to check the trimmed lexicon.
- **PSRAM.** [patches/dizione_npz_in_place.py](patches/dizione_npz_in_place.py) lets the phonemizer read its 1.8 MB
  model in place from flash (same output): 1.1 MB at boot instead of 3.7 MB.
- **Internal SRAM.** The engine's per-layer tables (114 KB) are built first thing at boot, where sanoTTS's 140 KB
  staging block used to be. C++ allocations go to PSRAM ([phon.cpp](firmware/main/phon.cpp)).

The sanoTTS fixes below are kept for the record; the sanoTTS build is no longer fetched.

## Problems found and fixed

- **TTS ran at half speed.** sanoTTS's SIMD kernels only read weights staged in internal SRAM. The upstream single
  arena (activations plus staged weights) needs about 330 KB of contiguous SRAM, which is not available next to the display.
  - Fix: [patches/sanotts_split_arena.py](patches/sanotts_split_arena.py) gives staged weights their own 140 KB
    internal block, reserved first thing at boot, and moves activations to a 1 MB PSRAM arena.
  - Result: RTF 0.75 → 0.37.
- **TTS duration blow-up, an upstream model bug.** On "and then it runs into the forest to find its friends before
  the sun goes down." the int8 duration model gives 26 consecutive tokens the maximum duration (80 frames), so
  4.5 s of speech becomes 18.6 s.
  - This is not a port bug: the unpatched upstream C code on the Mac gives the same output sample for sample
    ([tools/host](tools/host)).
  - Fix: the same patch resets any token at half the maximum or more to the utterance's median duration (16 tokens
    clamped). The sentence is now 4.1 s and loopback recovers most of it.
- **Display flushes failed.** The BSP's 50-row PSRAM draw buffers need a 46 KB internal bounce buffer on every flush.
  - Fix: [display.c](firmware/main/display.c) brings the display up with two 12-row internal buffers instead.
- **Mic and speaker could not switch.** They share one I2S port, and reconfiguring it at run time needs fresh internal
  DMA memory, which is gone once the models load.
  - Fix: both codecs open once at boot at 16 kHz full duplex. TTS audio goes through a 24-tap windowed-sinc resampler
    from 22.05 to 16 kHz.
  - This also lowered loopback WER from 0.40 to 0.31 compared with linear resampling.
- **SD writes failed.** Fix: a 4 KB DMA bounce buffer for the SD card is taken at boot.
- **Self-test crashed.** Oído keeps an 8 KB array on the stack. Fix: the self-test runs in its own task with a 32 KB stack.
- **USB console loses output.** IDF's USB-JTAG console drops whole writes when its connection check misfires (IDF-14303).
  - Lines and file transfers can go missing; `tools/fetch.py` still fails its checksum on some files.
  - Workaround: read the SD card directly.

## Open risks

- **Memory is tight.** With tiny-voca, 44 KB of internal SRAM stays free at idle (6 KB with sanoTTS), and PSRAM
  holds only 0.34 MB of ASR weights (1.2 MB before); the rest streams from flash. Flash is full: Oído v2a (7.7 MB) no
  longer fits.
- **TTS is slower than real time** (RTF ~1.4). Moving the most-used weights to PSRAM could help (upstream estimates
  2x on the matrix products) but competes with the ASR's PSRAM.
- **ASR misses words at the end.** Endings are often lost ("little dran", "cos" for colours). A longer pause or a short
  silence pad before finish may help; untested.
- **English only.** Nothing here recognizes or speaks Russian.
- **Flash.** Oído v2b plus its LM is 7.2 MB, which does not fit an 8 MB-flash board (for example the XIAO) next to the app and TTS.

## Recordings

With a microSD card in the slot, every turn is saved in `/sdcard/VOICE/` (8.3 names):
- `Unnnn.WAV`: what the recognizer heard (16 kHz)
- `Rnnnn.WAV`: the spoken reply (24 kHz)
- `Lnnnn.WAV`: self-test phrases
- `LOG.CSV`: transcript, reply and timings for each turn

The easiest way to collect them is to read the card on a computer. Recordings never go into git.

## Build and run

Needs ESP-IDF 5.5.x and about 2 GB of disk for `third_party/`.

```bash
./fetch_deps.sh
```

```bash
tools/flash.sh /dev/cu.usbmodem1101
```

```bash
APP_ONLY=1 tools/flash.sh /dev/cu.usbmodem1101
```

`fetch_deps.sh` also builds the phonemizer image: it trims the lexicon with `tools/host/trim_lexicon.sh` (about 20
minutes, once; the result is cached in `models/`) and packs it with `tools/build_phonemizer.py`. The first `flash.sh`
command writes everything: app, ASR model and LM, TTS model and phonemizer, at 460800 baud. `APP_ONLY=1` rewrites only
the app and partition table, leaving the models on the board.

Serial console commands, sent with `tools/serial_run.py PORT [--reset] CMD…`:
- the button actions: `listen`, `answer`, `stop`;
- speech: `say <text>`, `loop <text>` (TTS → ASR), `selftest` (8 phrases), `g2p <text>`, `prof` (TTS time per stage);
- diagnostics: `tone [hz]`, `rms`, `mem`, `pause <ms>`, `vol <n>`;
- SD card: `ls`, `get NAME`.

**Restore the factory firmware** (full 16 MB image, verified by SHA-256):

```bash
tools/restore.sh /dev/cu.usbmodem1101
```

The image is at `~/esp-backups/waveshare-amoled175-<mac>/full_flash_16MB.bin` and was taken before anything was flashed.
PR #1 asked that this board stay untouched. It was reflashed because this evaluation explicitly asked for it, and
`restore.sh` returns it to the factory state.

## Recent small models considered

Checked on 4 December 2026 for an ESP32-S3 with 8 MB PSRAM and 16 MB flash, fully on-device.

| Model | Kind | Status here | Why |
|---|---|---|---|
| [Oído v2](https://github.com/lokutor-ai/oido) (Nov 2026) | ASR, streaming, int4 | **used (v2b)** | the only open-vocabulary streaming ASR that runs faster than real time on one S3 core. v2a is more accurate (LibriSpeech test-clean 7.1 vs 10.6 % streaming) but larger (7.7 MB) and slower |
| [sanoTTS](https://github.com/Ampixa/sanoTTS) (Nov 2026) | TTS, int8 | used first, replaced | fast (RTF 0.37) but robotic: the on-chip model is a 567k-parameter cut-down voice; loopback WER 0.31 |
| [Ito](https://github.com/lokutor-ai/ito) v1.1 (Nov 2026) | TTS, 3.3 M params, streaming | phase 2 | text front end on chip since v1.1; streams, starting playback once a first chunk of 125 ms of audio is ready. Weights are gated on Hugging Face (accept terms first) and non-commercial |
| [Leokani](https://github.com/Milliwatt-Labs/leokani-arduino) 7M | TTS, 8-bit on S3 | not tried | Arduino library. It needs its own flash partition and leaves under 1 MB of PSRAM free, which would starve the ASR |
| [tiny-voca](https://github.com/ngxson/tiny-voca-esp32s3) 4.5M | TTS, Apache-2.0 | **used (F2 voice)** | chosen by ear; the only permissively licensed option. Built for the Waveshare S3-AUDIO board with IDF 6.1; runs here on IDF 5.5 |
| ESP-SR MultiNet7 | command recognition | not used | fixed command list, not open vocabulary |
