# P09 · Hardware simulator and portable toy core

**Own** `toy/hal/`, `toy/core/`, `toy/backends/sim/`, `toy/tests/`, `toy/CMakeLists.txt`, `.github/workflows/toy.yml` (shared with P08). Decisions: [ADR 0001](../../../adr/0001-hardware-abstraction-layer.md) (layered core over a HAL) and [ADR 0002](../../../adr/0002-toy-simulator.md) (native SDL2 simulator). C++17, CMake 3.20+, SDL2, CTest. Must build on Windows (Visual Studio 2022), Linux and WSL2.

**Goal.** Run the real toy core on a PC with a configurable display (resolution, round or rectangular), simulated mechanics (squeeze, stop, mute, shutter, ear servo, battery, temperature), and the PC's microphone and speaker, so behaviour can be built and tested before any board is on the desk. The same core later runs unchanged on the `esp32` and `linux` backends.

**Boundaries.** The core includes only `toy/hal/hal.hpp` and the standard library. Only the `sim` backend may include SDL. The simulator proves logic and timing in software; it cannot prove I²S timing, SPI frame rate, acoustics inside the plush, servo load or temperatures. Label its evidence *simulated* (master plan rule).

## Phase 1 · Simulator skeleton (PR "Build toy hardware simulator")

- [x] HAL interfaces: `Clock`, `Storage`, `Transport`, `Mic`, `Speaker`, `Eyes`, `Inputs`, `Motor`, `Camera`, `Power`, and `Board`.
- [x] Core slice: Idle / Listening / Speaking / Resting; squeeze-to-talk capture with min and max length; half-duplex playback; squeeze interrupts speech; physical stop silences at once and releases the servo; mic mute drops the capture; heat and flat-battery rest with hysteresis; idle dimming; blinking eyes; persisted turn counter. Until Phase 2 the toy plays the turn back ("parrot").
- [x] Eye renderer that lays out for any size and for round or rectangular panels, into RGB565.
- [x] `sim` backend and `toy-sim` executable: SDL2 window with zoom, round mask and status panel; keyboard and mouse controls; PC mic and speaker; display presets (GC9A01, AMOLED 1.75, ST7789, square, Pi 3.5"); run-time shape, size and preset changes.
- [x] Headless mode with a virtual clock, event scripts, WAV in/out and PNG screenshots, for CI.
- [x] Unit tests of the core on the sim board and two scripted headless runs (`ctest`).
- [x] CI on Ubuntu (installed SDL2) and Windows (SDL2 downloaded by CMake), plus a headless-only build.

Acceptance: `cmake -S toy -B build/toy && cmake --build build/toy --config Release && ctest --test-dir build/toy -C Release --output-on-failure`, then run `toy-sim` and do one squeeze-to-talk turn with the PC mic.

## Phase 1b · Local brain and the introduction scenario (PR "Build child introduction scenario")

- [x] `BrainLink` seam in the core: `begin` / `turn` / `noAnswer` / `stopped` / `poll`, one call per P01 message. Thinking mode, answer timeout, replies with speech, caption, display scene and eye accent colour. Parrot stays the no-brain fallback.
- [x] Cartoon face: a mouth that articulates with the reply audio (loudness opens it, zero-crossing rate makes it wide or round), plus idle, listening and thinking mouths.
- [x] Plush face with moods ([face rendering](../../../research/face-rendering.md)): `FaceRenderer` interface, the plush face as default and the classic one behind `--face classic` / G; `BrainReply.mood` from the LLM's `"mood"` or `brain::guessMood`; teeth on hissing sounds; F7 mood preview; `--face-gallery`.
- [ ] Measure the plush face's frame time on the XIAO ESP32S3 + GC9A01.
- [x] Display scenes drawn by the core for any panel: caption (name), number with candles (age), full-panel colour, confetti; Latin + Cyrillic bitmap font.
- [x] `toy/brain`: RU/EN rule-based understanding, child profile, introduction scenario with confirmation, correction, recall, resume, re-prompt, restart and language switch. No HAL or core dependency.
- [x] `toy/bridge`: the scenario behind `BrainLink` with `Recognizer` and `Voice` interfaces; profile in HAL `Storage`.
- [x] Simulator: typed child words (Enter), scripted `child` lines with `idle+N` / `+N` timing, OS voice (SAPI / espeak-ng) or babble, conversation panel, `--brain`, `--lang`, `--voice`, `--forget`.
- [x] Tests: brain unit tests (understanding, scenario in both languages, recall, resume, the scenario through the core on the sim board) and headless RU and EN introduction runs in CTest.
- [x] sherpa-onnx `Recognizer` for the simulator: Parakeet TDT 0.6B v3 int8 on the PC mic, loaded at run time from `.toy-sim/stt` (`toy/tools/get-stt.ps1` / `.sh`), worker thread so the window stays live, typed words as fallback.
- [ ] sherpa-onnx `Voice` (TTS chosen by the listening test).
- [ ] Word error rate on real children's answers (names, nicknames) at toy distance.
- [ ] Measure font memory and scene draw time on the ESP32-S3 when the `esp32` backend starts.

Acceptance: `toy-sim` runs the whole introduction in Russian or English with typed answers, shows the name, age and colour, and greets the child by name on the next start.

## Phase 2 · Talk to a brain over P01

Depends on P01's schema and fixtures.

- [ ] Add a P01 client to the core: `hello` with capabilities from the HAL (capture rate, half duplex, display size and shape, camera), `turn.begin` / 20 ms PCM frames / `turn.end` with SHA-256, `turn.saved`, `reply.start/audio/end`, `stop`.
- [ ] Durable turn queue in `Storage`: write before send, remove after `turn.saved`, replay after restart.
- [ ] WebSocket `Transport` in the sim backend (`--brain ws://…`). Keep parrot mode as the offline fallback.
- [ ] A small mock brain for local runs (TypeScript or Java, the owner's choice) that echoes or speaks a canned reply, so the simulator demo needs no house. The in-process C++ local brain (phase 1b) already gives a no-house demo; the mock brain's job is to prove the P01 path.
- [ ] Replay P01 golden fixtures unchanged against the core on the sim backend.

Acceptance: the naming scenario runs from `toy-sim` against the mock brain and against the house, changing only the URL.

## Phase 3 · Camera and stills

- [ ] Sim camera from an image file or folder (`--camera-jpeg`, round robin), refused while the shutter is closed.
- [ ] Optional webcam source (OpenCV or SDL3 camera) behind a build option.
- [ ] Core answers the house's capture request with one JPEG on the same socket or a refusal.

## Phase 4 · Fidelity and fault injection

- [ ] Display: cap the frame rate to the measured SPI rate of the target panel; optional colour-depth preview.
- [ ] Audio: small-speaker filter and volume cap preview; mic gain and noise; I²S underrun and dropped-frame injection.
- [ ] Network: latency, drop and reconnect injection on the `Transport`.
- [ ] Storage: power cut during `put` (prove the atomic write and queue replay).
- [ ] Power: battery drain and heat model driven by activity (speaker, Wi-Fi, camera), using bench numbers from the journal when they exist.
- [ ] Record measured latencies on the simulator (squeeze-to-eyes, stop-to-silence) as the baseline the boards must meet.

## Phase 5 · Target emulators in CI (ADR 0002 option C)

- [ ] Cross-build the core for Arm64 and run the unit tests under `qemu-aarch64` (Docker `--platform linux/arm64`) once the `linux` backend starts.
- [ ] Build the core as an ESP-IDF component and boot it in Espressif QEMU (ESP32-S3) with the `esp_lcd_qemu_rgb` virtual panel once the `esp32` backend starts.
- [ ] Optional: Wokwi scenario for buttons and servo on the ESP32-S3 build.

## Phase 6 · Optional browser build (ADR 0002 option D)

- [ ] Build `toy-sim` with Emscripten (SDL2 port) so the simulator opens from a link; WebAudio for mic and speaker.

## Risks

| Risk | Mitigation |
|---|---|
| Behaviour tuned on the PC does not hold on the ESP32 (RAM, CPU, audio timing) | Keep the core allocation-light; Phase 5 boots it on ESP32-S3 QEMU early; P04 measures on the board |
| Simulator drifts from the HAL contract | The sim backend implements the same interfaces; core tests run on it; CI builds the core without SDL |
| PC audio devices differ (Windows WASAPI, WSLg PulseAudio) | Tone and WAV sources and headless mode keep tests independent of devices |
