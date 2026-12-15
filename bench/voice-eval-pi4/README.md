# Voice evaluation on a Raspberry Pi 4 (4 GB)

The same speech models as the [ESP32-S3 evaluation](../voice-eval/README.md), run on Linux aarch64 as a candidate
"house" or alternate brain: Oído v2b streaming ASR with its GRU LM, and tiny-voca F2 TTS with the dizione phonemizer.
Then larger models that fit a Pi but not the ESP32: Oído v2a, Oído's int8 Conformer-CTC models, Piper and Whisper.

Date: December 14, 2026. Board: `arpi`, Raspberry Pi 4 Model B **Rev 1.2** (Cortex-A72 at **1.5 GHz**; boards from
Rev 1.4 run at 1.8 GHz), 4 GB, Ubuntu 22.04.5, kernel 5.15.0-1113-raspi, `ondemand` governor, no extra cooling known.
Home Assistant (a Supervised install) normally runs on it: it was stopped and disabled for the tests (see **The board**).
Engines pinned in [../voice-eval/fetch_deps.sh](../voice-eval/fetch_deps.sh) (Oído `c8d6032`, tiny-voca `272c24d`;
model SHA-256s verified). The ESP32 tables were measured natively on the Pi with GCC 11.4; the real-speech tables with
the static GCC 12 binary built in an arm64 container ([build.sh](build.sh) `STATIC=1`), which gives the same numbers.
Flags: `-O3 -ffp-contract=off -mcpu=cortex-a72`.

## Result: the ESP32 pair

The tests are the ESP32 README's: [pi_voice_bench.c](pi_voice_bench.c) copies the firmware's ASR setup (streaming,
model-default chunks, 320-sample feeds, GRU LM, beam 2 / top-k 3, LM weight 0.3, bonus 0.5), its TTS chunking and seeds,
its 24 → 16 kHz windowed-sinc resampler and its WER code, over the 8 `SELFTEST[]` phrases (58 words, 17.4 s of audio).
[run_pi.sh](run_pi.sh) runs every row below.

| | ESP32-S3 (Dec 4) | Pi 4, measured | Pi 4, estimated before (simulation) |
|---|---|---|---|
| **ASR** Oído v2b + LM, beam 2 / top-k 3 | RTF 0.79–0.84, one core | **RTF 0.094**, one core | 0.096 (0.06–0.17) |
| ASR compute after end of speech | 199–202 ms | **28 ms mean, 38 ms max** | 30 / 40 ms |
| **TTS** tiny-voca F2 int8 + dizione | RTF 1.37–1.43, both cores | **RTF 0.176**, one core; **0.100** on two | 0.19 (0.11–0.34) |
| TTS first audio, "Hello! Meow! I heard: hello." | 0.99 s | **120 ms** one core, **71 ms** two | 0.12 s |
| TTS with upstream's portable kernels | — | RTF 0.90, first audio 0.71 s | 1.6 (0.95–2.8) |
| **Loopback WER** (8 phrases, 58 words) | **0.086** (5 errors) | **0.086** (5 errors) | 0.086 (container, QEMU) |
| RAM (peak resident) | PSRAM full, 44 KB SRAM free | **29.5 MB** (v2b), 33 MB (v2a or full phonemizer) | 27 / 31 MB |
| Model load (SD card, warm cache) | — | ASR + LM 40–90 ms, TTS + phonemizer 40 ms (175 ms full phonemizer) | — |
| Flash / storage | 16 MB full; v2a does not fit | 27 MB of model files | |
| CPU | ASR one core, TTS two cores | one core busy ≈ 27 % of the audio's length (ASR + TTS); three idle | |
| **Sustained, all 4 cores at 100 %** (600 s, 4 copies of v2a beam 4) | — | **max 51.6 °C, 1500 MHz throughout, `get_throttled` 0x0**; RTF degrades 10–20 % (TTS 0.185–0.212, ASR 0.129–0.140) | |

The errors are the ESP32's: the four recorded word splits ("to day", "to morrow" ×2) plus "sing" → "think".

Pi-only options on the same loopback (measured on the Pi, one core unless marked):

| ASR | Loopback WER | ASR RTF | Finish mean / max |
|---|---|---|---|
| v2b, beam 2 / top-k 3 (ESP32 setting) | 0.086 | 0.094 | 28 / 38 ms |
| v2b, beam 4 / top-k 6 | 0.086 | 0.101 | 29 / 40 ms |
| v2b, beam 8 / top-k 8 | 0.086 | 0.116 | 32 / 45 ms |
| **v2a**, beam 2 / top-k 3 | **0.069** | 0.115 | 35 / 49 ms |
| v2a, beam 4 / top-k 6 | 0.069 | 0.124 | 37 / 52 ms |
| v2a, beam 8 / top-k 8 | 0.069 | 0.137 | 41 / 58 ms |
| v2b, two threads | 0.086 | 0.088 | 32 / 37 ms |
| v2a beam 4, two threads | 0.069 | 0.113 | 42 / 50 ms |

The estimate was right for the wrong reason: it assumed 1.8 GHz and 1.2 instructions per cycle; this board runs at
1.5 GHz and achieves about 1.5 (207 M instructions per second of audio in 0.094 s for ASR, 403 M in 0.176 s for TTS).
A Rev 1.4+ board at 1.8 GHz should be about 17 % faster again.

## Larger models (real speech)

The 8-phrase loopback is synthetic speech and cannot separate the ASR models (v2a fixes one word). For that: 73 clips of
real read speech, LibriSpeech dev-clean (`hf-internal-testing/librispeech_asr_dummy`, CC BY 4.0), 481 s, 1150 words,
fed at 16 kHz through the same harness (`--eval DIR`; same LM settings, beam 4 / top-k 6 unless marked). Measured on the
Pi, one thread. "Finish" is the compute after the clip ends: for streaming, the last chunk; for utterance mode, the
whole clip, which only starts once the speaker stops.

| ASR | Size | Mode | WER | RTF | Finish mean / max | Peak RAM |
|---|---|---|---|---|---|---|
| Oído v2b, beam 2 (ESP32 setting) | 6 MB | streaming | 0.157 | 0.090 | 31 / 61 ms | 25 MB |
| Oído v2a, beam 2 | 9 MB | streaming | 0.135 | 0.112 | 40 / 80 ms | 29 MB |
| Oído v2a | 9 MB | streaming | 0.119 | 0.117 | 41 / 84 ms | 29 MB |
| Oído v2a, `--chunk 16` (larger chunks) | 9 MB | streaming | **0.098** | 0.109 | 71 / 129 ms | 29 MB |
| Oído v2a | 9 MB | utterance | 0.077 | 0.113 | 0.74 / 3.8 s | 29 MB |
| Oído `oido_stream` (int8 Conformer-CTC) | 14 MB | streaming | **0.081** | 0.299 | 157 / 281 ms | 42 MB |
| Oído `oido_stream` | 14 MB | utterance | 0.055 | 0.329 | 2.2 / 11.5 s | 42 MB |
| Oído `nemo8` (int8 Conformer-CTC small) | 14 MB | utterance | **0.049** | 0.329 | 2.2 / 11.5 s | 42 MB |
| Whisper tiny.en `q8_0` (whisper.cpp, **4 threads**, greedy) | 44 MB | utterance | 0.107 | 0.508 | ≈ 3.3 s (RTF × clip) | — |
| Whisper base.en `q8_0` (4 threads, greedy) | 82 MB | utterance | 0.101 | 1.137 | ≈ 7.5 s | — |
| Whisper small.en `q8_0` (4 threads, one 5.9 s clip) | 264 MB | utterance | — | 4.5 | 26.7 s (encode 23.2 s) | — |

- **Whisper loses on every axis here.** tiny.en on four cores is 5× slower than Oído v2a on one and no more accurate
  (0.107 against 0.098 streaming, 0.077 utterance); base.en is slower than real time; small.en takes 27 s for a 6 s
  clip. Most of the time is the encoder, which always processes a 30 s window (`-ac` would shrink it; not measured).
  It does not stream, so every result arrives after the whole clip is decoded. Built in a container with
  [build_whisper.sh](build_whisper.sh), run with [alt_models.sh](alt_models.sh) `whisper`.

- **The cheapest real gain is v2a with 16-frame chunks:** WER 0.157 → 0.098 (−37 %) for 20 % more compute and
  40–70 ms more delay after speech. It is a flag, not a new model.
- **`oido_stream` is the best streaming model:** WER 0.081 (half of v2b's), still 3× faster than real time on one core,
  finishing 157 ms after speech on average. Next step up if v2a is not enough.
- **Utterance mode is the most accurate but waits for the whole clip:** `nemo8` reaches 0.049, but a 10-second
  sentence finishes 3 s after the speaker stops on one core (11.5 s for the longest 35-second clip). Fine for a
  short command; too slow for conversation unless split across cores or run while the speaker is still talking.
- Upstream reports for Oído on LibriSpeech test-clean: v2b 10.6 %, v2a 7.1 % streaming. This sample is smaller
  (1150 words) and dev-clean; the ranking is what matters.

## Larger TTS: Piper

[Piper](https://github.com/OHF-Voice/piper1-gpl) (`piper-tts` 1.9.1, GPL-3.0, VITS on ONNX Runtime) is the usual Pi TTS.
Three voices, run with [piper_bench.py](piper_bench.py) via [alt_models.sh](alt_models.sh) `piper`; the 8 phrases go
through the same loopback (resampled 22.05 → 16 kHz, Oído v2b, beam 2).

| Voice | Size | Threads | Load | RTF | First audio ("Hello!") | Loopback WER |
|---|---|---|---|---|---|---|
| tiny-voca F2 (reference point) | 5 MB (+ 2.4 MB phonemizer) | 2 | 40 ms | **0.100** | **71 ms** | **0.086** |
| `en_US-hfc_female-medium` | 63 MB | 1 | 7.4 s | 0.970 | 809 ms | 0.121 |
| `en_US-hfc_female-medium` | 63 MB | 4 | 7.4 s | 0.396 | 341 ms | |
| `en_US-amy-medium` | 63 MB | 4 | 6.6 s | 0.377 | 756 ms | 0.121 |
| `en_US-lessac-high` | 114 MB | 4 | 9.8 s | 2.616 | 1531 ms | 0.103 |

- **Medium voices run, at 4× tiny-voca's cost** on all four cores, with a 7 s load (keep the process resident).
  They are not more intelligible to Oído (0.121 against 0.086); whether they sound nicer to a child is a listening test.
- **High voices are too slow** (RTF 2.6 on four cores).
- Licences: Piper is GPL-3.0; the `hfc_female` voice is CC BY-NC-SA 4.0, `lessac` the Blizzard 2013 licence, `amy`
  per its model card. tiny-voca stays the only commercially usable option here.

## A local LLM brain

The toy's brain (`toy/brain`) asks a cloud LLM to read each turn: a fixed ~1,600-token system prompt (rules, JSON
schema, age band) plus a per-turn JSON message (step, profile, up to 20 memories, recent exchanges), answered with one
JSON object of 60–200 tokens. Today Gemini Flash-Lite does it in 0.5–0.8 s. Can the Pi do it locally?

[brain_turns.cpp](brain_turns.cpp) builds the brain's exact prompts for 12 moments with a known right answer (Russian
name, name plus toy name, a name correction, "скоро шесть будет" → 5, "такой как небо" → blue, an off-topic aside, a
concern, a joke request, a new memory, a riddle answer, "говори по-английски", English age) and scores the replies with
the brain's own parser (`parseUnderstanding`). [llm_turns.py](llm_turns.py) sends them to `llama-server` in order, as
`LlmChain` does (temperature 0.4, `max_tokens` 600, JSON mode, Qwen3.5 thinking off); the server keeps the system
prompt cached, so only the first turn reads all of it. Pi 4, four threads, llama.cpp `f5b4584`, Q4_0 weights:

| Model (Q4_0) | Russian | RAM | Valid JSON | Right intent | Right facts | First turn | Mean turn | Generation |
|---|---|---|---|---|---|---|---|---|
| Qwen3.5-0.8B | yes | 1.1 GB | 12/12 | 6/12 | 3/12 | 77 s | 31 s | 4.5 tok/s |
| Qwen2.5-1.5B-Instruct | yes | 1.9 GB | 2/12 | 1/12 | 1/12 | 151 s | 36 s | 2.9 tok/s |
| Vikhr-Qwen-2.5-1.5B (Russian fine-tune) | strong | 1.9 GB | 9/12 | 8/12 | 6/12 | 151 s | 124 s | 2.8 tok/s |
| Qwen3.5-2B | yes | 2.2 GB | 12/12 | 8/12 | **7/12** | 172 s | 78 s | 2.3 tok/s |

- **No local model is usable as the brain.** The best one, Qwen3.5-2B, gets 7 of 12 facts right and takes 78 s a turn
  (172 s for the first); the cloud takes under a second. Even a perfect model would wait 15–40 s per reply here: a
  100-token JSON answer at 2–5 tokens/s.
- **The small ones fail in their own ways.** Qwen3.5-0.8B writes valid JSON but invents names ("Sergey", "Masha" in
  Latin letters) and repeats a remembered fact ("Котики такие мягкие и пушистые!") as the reply to everything.
  Qwen2.5-1.5B drops the schema after two turns (`{"reaction": …}` only). Vikhr understands Russian best but
  rambles: 3 of 12 replies ran to the 600-token cap (3.5 minutes each).
- Per-turn replies are in [llm_results/](llm_results/) (`score-*.txt`: the parser's verdict per turn).

**Engines and formats** (`llama-bench` / MNN `llm_bench`, 512-token prompt, 64 generated tokens, four threads):

| Model | llama.cpp Q4_K_M | llama.cpp Q4_0 | llama.cpp Q8_0 | MNN 4-bit |
|---|---|---|---|---|
| Qwen3.5-0.8B (prompt / generation, tok/s) | 15.7 / 5.2 | **29.8** / 5.4 | 26.5 / 3.8 | 26.5 / **6.1** |
| Qwen2.5-1.5B | | **16.3** / 3.6 | | 11.1 / **3.7** |
| Qwen3.5-2B | | **13.0** / 2.5 | | 12.8 / **2.7** |

- **Q4_0 is the format for the A72.** llama.cpp repacks Q4_0 weights at load (`q4_0_4x8`, its path for ARM cores
  without `SDOT`), which doubles prompt reading against Q4_K_M. Q8_0 reads no faster and generates 30 % slower.
- **MNN** (Alibaba, its own exports from `taobao-mnn`) generates 5–13 % faster and reads prompts up to 30 % slower.
  It is a wash, and it has no OpenAI-style server.
- **Not tried:** ik_llama.cpp (its fast ARM kernels need `SDOT`, so on the A72 it is plain ggml); the GPU (see below).
- **What would make a local brain work:** a much shorter task (classify intent and fill two fields in ~150 prompt
  tokens and ~20 output tokens: a few seconds here, unmeasured), or a faster house computer. A Pi 5 has `SDOT` and
  `i8mm` and roughly 2–3× the A72's speed per core; that alone does not bring a 2B model under a second either.

## GPU and other acceleration on a Pi 4

- **There is no NPU, and the GPU does not help.** The Pi 4's VideoCore VI has a Vulkan 1.2 driver (Mesa `v3dv`,
  installed here: `/dev/dri/renderD128`). None of the engines here (Oído, tiny-voca, Piper's ONNX Runtime) has a GPU
  backend for it. whisper.cpp does (`GGML_VULKAN`): built for the Pi ([build_whisper.sh](build_whisper.sh)), it finds
  the GPU (`V3D 4.2.14 (V3DV Mesa)`, no FP16, no integer dot product, 16 KB shared memory, warp 16) and then refuses
  to start: "Shared memory size too small for matrix multiplication". The V3D peaks around 30 GFLOPS (fp32), no more than
  the four A72 cores' NEON. Raising `gpu_mem`/CMA does not help: the 16 KB is on-chip workgroup memory, fixed by the
  hardware. Smaller shader tiles or fp32 weights could make it start, but with no FP16 and the same LPDDR4 as the CPU it
  would at best match the CPU. OpenCL (`rusticl`, `clvk`) would hit the same hardware limits.
- **What does help, all measured above:**
  - **NEON kernels and `-O3`.** tiny-voca's int32/NEON kernels ([tv_kernels_fast.c](tv_kernels_fast.c)) make TTS
    5× faster than upstream's portable ones (RTF 0.176 against 0.90). GCC vectorizes Oído's int8 loops only at `-O3`.
  - **int8 weights.** The A72 has NEON int8 multiplies but no FP16 arithmetic: whisper.cpp's `q8_0` models are
    faster than its `f16` ones, `q5_0` slower again.
  - **More cores.** Two threads make TTS 1.8× faster (RTF 0.100, first audio 71 ms). ASR on two threads gains
    little (the jobs are small). ASR and TTS can each have their own core, leaving two for anything else.
  - **A Rev 1.4+ board** (1.8 GHz) or a Pi 5 (Cortex-A76 at 2.4 GHz with `SDOT`, roughly 2–3× a Pi 4 here).
- **Thermals are not the limit.** Four cores at 100 % for 10 minutes peaked at 51.6 °C with no throttling.

## Verdict

**Yes, the Pi 4 runs the ESP32 pair easily** (ASR 0.094, TTS 0.176 of real time on one core each, the ESP32's exact
transcripts, 30 MB of RAM), and it has room for better models. Recommended Pi configuration, all measured here:

1. **ASR:** Oído v2a, beam 4, `--chunk 16` (real-speech WER 0.098 against 0.157, 71 ms after speech). Or, if that is
   not accurate enough on the toy's recordings, `oido_stream` (WER 0.081, 157 ms after speech, one core at 30 %).
2. **TTS:** tiny-voca on two threads (first audio 71 ms), or a Piper medium voice on four cores if a nicer voice is worth 4× the CPU and 0.3–0.8 s first audio.
3. No GPU: the Pi 4's GPU cannot run any of these. Spend the spare cores instead.
4. **Brain: keep the cloud LLM.** The best local model (Qwen3.5-2B) takes 78 s a turn and gets 7 of 12 facts right.

The toy's real problem is unchanged: recognition of live, distant children's speech is unproven; LibriSpeech is clean
adult read speech. And the models are English-only and non-commercial (Oído and its LM: CC BY-NC-SA 4.0), while the house
plan (architecture §4) needs Russian.

## Method

- **Build.** [build.sh](build.sh) compiles the pinned upstream C/C++ sources from `../voice-eval/third_party` unchanged,
  plus the firmware's `phon.cpp` and the dizione in-place patch, `-O3 -ffp-contract=off -mcpu=cortex-a72`. It builds two
  binaries: `pi_voice_bench` (int32/NEON tiny-voca kernels, [tv_kernels_fast.c](tv_kernels_fast.c)) and
  `pi_voice_bench_ref` (upstream `tv_kernels_ref.c`). Built natively on the Pi (GCC 11.4, 1m40s) and, faster, in an arm64
  container on an Apple Silicon Mac (`STATIC=1`, GCC 12.2); both give the same results. [build_whisper.sh](build_whisper.sh)
  builds whisper.cpp v1.9.6 (CPU and Vulkan) in a `debian:bookworm` arm64 container.
- **Tests.** [run_pi.sh](run_pi.sh): the ESP32 tests, every Pi-only option, the reference kernels, and a sustained run
  (`PAR` copies for `SUSTAIN` seconds) sampled every 2 s for temperature, ARM clock, `vcgencmd get_throttled`, per-core
  load and RSS. [alt_models.sh](alt_models.sh): the larger models; `fetch` downloads them on the Mac, then `oido`,
  `piper` and `whisper` run on the Pi. [piper_bench.py](piper_bench.py) times Piper on the same 8 phrases.
- **Correctness checks** (before the Pi was available): the binary in a 4-CPU, 4 GB arm64 container and under
  `qemu-aarch64 -cpu cortex-a72` (which rejects instructions the A72 lacks) gave the same WER as the Pi; `objdump`
  finds no `SDOT`/`UDOT`. Both kernel builds give byte-identical TTS audio, 0 QACC saturations. `-O2` and `-O3` give
  identical transcripts and audio.
- **Speed estimate** (superseded by the measurements, kept for the comparison above): Valgrind (callgrind) instruction
  counts per stage on the Pi binary, divided by an assumed IPC × clock. QEMU has no timing model, and a Docker CPU quota
  does not slow a core proportionally (12.5 % of a core ran TTS 40–55× slower, not 8×); neither was used for speed.

## What was fixed

- **No NEON path in tiny-voca.** Upstream ships Xtensa PIE assembly and a portable reference file that emulates the S3's
  20-bit saturating accumulator with a compare on every multiply-accumulate (TTS RTF 0.90 on the Pi: barely real time).
  [tv_kernels_fast.c](tv_kernels_fast.c) accumulates in int32 with NEON `SMULL`/`SADDW` (A72 has no `SDOT`). With 0
  saturations the result is the same integer, and the audio is byte-identical. 8.5× fewer instructions, 5× faster.
- **Oído's generic C kernels vectorize only at -O3.** At upstream's `-O2`, GCC does not vectorize the int8 dot-product
  reductions. `-O3`: ASR 1.8× faster on v2b, 2.5× with beam 8, identical transcripts. No hand-written NEON in Oído yet.
- **Threads.** Both engines have a two-worker hook (`tasr_parallel`, `tv_parallel2`), serial by default off the ESP32.
  The harness and kernels provide pthread versions (`--threads 2`).
- **Harness options** for the larger models: `--chunk N`, `--left N` (streaming context), `--utterance`
  (`tasr_nemo_transcribe`, needed by `nemo8`/`nemo4`), `--eval DIR` (WAVs + `refs.tsv`, WER and timing per clip).

## The board

`arpi` runs a Home Assistant Supervised install. Before the tests it was stopped and disabled so it would not compete for
the CPU: `systemctl disable --now hassio-supervisor haos-agent hassio-apparmor`, and every `hassio_*` and `homeassistant`
container set to `--restart=no` and stopped. Docker itself was left running. To bring Home Assistant back:

```bash
sudo systemctl enable --now hassio-apparmor haos-agent hassio-supervisor
```

```bash
docker update --restart=always hassio_observer
```

(the Supervisor starts the other containers itself.)

## Open risks

- **Real recordings at toy distance** are still untested: LibriSpeech is clean adult read speech.
- **English only, non-commercial.** As on the ESP32.
- **Audio path not exercised.** No microphone, speaker, Wi-Fi streaming from the toy, or voice activity detection on the
  Pi; the timings are compute only. A house that also runs an LLM shares these four cores.

## Run it on a Pi 4

Build in an arm64 container on the Mac (seconds) and copy the binaries, models and this folder to the Pi:

```bash
docker run --rm --platform linux/arm64 -v "$PWD/..":/w -w /w/voice-eval-pi4 debian:bookworm bash -c 'apt-get update -qq && apt-get install -y -qq gcc g++ python3 >/dev/null && STATIC=1 ./build.sh'
```

```bash
cd .. && rsync -aR voice-eval-pi4 voice-eval/models voice-eval/patches voice-eval/third_party voice-eval/firmware/main pi:voice-bench/
```

Or build on the Pi itself with `./build.sh`. Then, on the Pi:

```bash
PAR=4 SUSTAIN=600 ./run_pi.sh
```

Larger models: `./alt_models.sh fetch` and `./build_whisper.sh` (in the container) on the Mac, a folder `libri/` of
16 kHz WAVs with a `refs.tsv` (name, tab, transcript), then `./alt_models.sh oido`, `piper` and `whisper` on the Pi.

Local LLM: clone `llama.cpp` and `MNN` into `alt/`, run `./llm_fetch.sh` on the Mac and `./build_llm.sh` in the
container, build `brain_turns` on the Mac (`c++ -std=c++17 -I../../toy/brain/include brain_turns.cpp` plus the
`toy/brain/src` files except the voice ones), `brain_turns dump > alt/llm/turns.jsonl`, rsync `alt/llm`,
`llm_turns.py` and `llm_bench.sh`, then `./llm_bench.sh MODEL.gguf …` on the Pi and
`brain_turns check < alt/llm/replies-MODEL.jsonl` on the Mac.
