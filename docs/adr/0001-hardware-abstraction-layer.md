# ADR 0001 · Hardware abstraction layer for the toy

- **Status:** Proposed (December 14, 2026). Becomes Accepted when the owner picks an option.
- **Deciders:** project owner
- **Related:** [architecture handoff](../handoffs/architecture.md), [P01 contracts](../superpowers/plans/packages/01-contracts.md), [P04 device](../superpowers/plans/packages/04-device.md), [Arm and STM32 options](../research/arm-and-stm32-board-options.md), [phone-class Arm](../research/phone-class-arm-boards.md), [budget Zero-size Linux](../research/budget-zero-size-linux-boards.md), [on-device voice bench](../../bench/voice-eval/README.md)

## Context

The toy started as an ESP32-S3 with a round screen (the Waveshare AMOLED-1.75 bench, then the XIAO ESP32S3 Sense + GC9A01 plan). Performance requirements now point to a Raspberry Pi or another Arm Linux board inside the toy. The hardware may change again. The toy's behaviour must be written once and reused whatever board is inside.

What exists today:

- **Planning and research only for the product.** No P01–P08 code has landed. The only code is `bench/voice-eval`, a C/ESP-IDF measurement app for the Waveshare board. It calls BSP and ESP-IDF APIs directly from `main.c`, so it is a reference for drivers and memory limits, not a base to port.
- **One boundary already exists.** P01 defines a versioned WebSocket protocol between toy and house (`hello`, `turn.begin/end`, `turn.saved`, `reply.*`, `stop`, stills). P04 already asks for a "portable C++ state machine, board-specific drivers" and simulator interfaces for clock, flash, transport, display, microphone, speaker, shutter and motor.
- **Measured ESP32 limits.** With on-device speech the S3 had 6–44 KB of internal SRAM free at idle, and TTS ran slower than real time (RTF ≈ 1.4). Anything added to the ESP32 must be small and native.

Three hardware topologies are on the table, and the design has to serve all of them:

| | Topology | Who does what |
|---|---|---|
| T1 | **ESP32 thin client + house** (current plan) | ESP32 runs the device; Ubuntu house runs speech, dialogue, memory |
| T2 | **Linux SBC alone in the toy** (Pi 5, Pi Zero 2 W, Orange Pi Zero 3W, Radxa …) | One Arm board does device I/O and some or all of the brain |
| T3 | **Linux SBC + ESP32 co-processor** (the research docs' suggestion) | ESP32 keeps instant eyes/squeeze/stop/motor; Linux runs speech and vision over USB/UART |

## What has to be isolated

"Toy logic" splits into three parts with different needs:

1. **Reflexes.** Squeeze starts a turn, physical stop silences everything, mic mute, eye animation, thermal throttle, durable turn queue, cached songs and tap games when the brain is unreachable. They need millisecond latency, must work offline, and must fit on an ESP32.
2. **Behaviour (the brain).** Dialogue, games, character, memory, parent authority, ASR/TTS/vision. Heavy, changes often, already planned on the house.
3. **Hardware access.** Audio in/out, display, buttons/FSR, servo PWM, camera, storage, clock, network, battery/temperature.

The layer must keep (1) and (2) free of (3), and let (2) move between the house and the toy.

## Options

### A. Native C++ HAL with per-platform backends

A portable C++17 core (state machine, turn queue, P01 client, reflex games) depends only on small interfaces: `Clock`, `Storage`, `Transport`, `Mic`, `Speaker`, `Eyes`, `Inputs`, `Motor`, `Camera`, `Power`. Backends: `esp32` (ESP-IDF, I²S, LVGL/GC9A01), `linux` (ALSA, DRM/fbdev or spidev for the GC9A01, libgpiod, V4L2/libcamera), and `host` (files/SDL for tests and the simulator). The core builds as an ESP-IDF component and as a plain CMake library.

- **+** Smallest footprint on ESP32; no interpreter. Real-time audio paths stay native.
- **+** Host tests run the same core on a laptop (P04 already plans CTest).
- **+** On Linux the same binary is just another backend; Pi performance is unused headroom.
- **−** Behaviour written in C++ is slow to iterate on and is not the owner's main language.
- **−** On its own it does not say where the brain runs.

### B. Protocol boundary only ("body" and "brain" processes)

Hardware is wrapped by a thin "body" service that exposes primitive events and commands (`squeeze`, `play_pcm`, `show_eyes`, `move_ear`) over a local protocol. All behaviour, including reflexes, runs in a brain process in any language (TypeScript, Java, Python) on the house or on the Pi.

- **+** Behaviour in a high-level language, easy to swap hardware: write a new body.
- **+** Very testable: the brain is ordinary server code.
- **−** In T1 the ESP32 cannot host the brain, so stop, mute, offline songs and the turn queue would depend on Wi-Fi. Those must work offline (master plan "Offline behavior"), so they end up duplicated in firmware anyway.
- **−** Every reflex pays a network round trip; stop-to-silence and squeeze-to-eyes get worse.

### C. Cross-platform scripting runtime on both targets

Write the toy logic once in JavaScript/TypeScript (Moddable SDK / XS, which targets ESP32-S3 and desktop hosts) or compile it to WebAssembly (WAMR, which has an Espressif ESP-IDF component and runs on Linux). Native code provides only drivers.

- **+** One codebase in TypeScript, the owner's language.
- **−** The runtime and heap compete with audio buffers and any on-device speech for the scarce internal SRAM measured on the S3.
- **−** GC pauses and interpreter overhead on the audio and stop paths; the drivers are still native, so the HAL still has to be written.
- **−** Smaller ecosystem; debugging spans two runtimes on two platforms. A bet on a toolchain rather than a boundary.

### D. Layered: native reflex core over a HAL, behaviour behind the P01 protocol (recommended)

Combine A and B, cutting at the two places that already exist in the plan:

```
 ┌──────────────── Brain (any language; house or on-toy Linux) ────────────────┐
 │ dialogue · games · character · memory · ASR/TTS/vision · parent authority    │
 └───────────────────────────────▲──────────────────────────────────────────────┘
                                 │  P01 device protocol (WebSocket; loopback, LAN or UART framing)
 ┌───────────────────────────────┴──────────────────────────────────────────────┐
 │ Toy core (portable C++17, identical source everywhere)                       │
 │ state machine · durable turn queue · P01 client · stop/mute/thermal safety · │
 │ cached songs and tap games · eye animation scheduler                         │
 └───────────────────────────────▲──────────────────────────────────────────────┘
                                 │  HAL interfaces (C++ abstract classes, no platform headers)
 ┌──────────────┬────────────────┴───────┬───────────────────────┬──────────────┐
 │ esp32 backend│ linux backend          │ host/sim backend      │ (future: STM32,│
 │ ESP-IDF, I²S │ ALSA, DRM/spidev,      │ WAV files, SDL window,│  other Arm)    │
 │ LVGL, LEDC   │ libgpiod, V4L2, sysfs  │ fake clock, faults    │               │
 └──────────────┴────────────────────────┴───────────────────────┴──────────────┘
```

How the topologies map:

- **T1:** core + `esp32` backend on the ESP32; brain on the house over Wi-Fi. This is today's plan with the interfaces made explicit.
- **T2:** core + `linux` backend on the Pi; brain runs on the same Pi and the core connects to `ws://127.0.0.1`. Pieces of the brain that are too slow on the Pi (a large LLM, for example) can stay on the house behind the same protocol. Nothing in the core changes.
- **T3:** core + `esp32` backend on the ESP32; the `Transport` backend frames P01 over USB/UART to the brain on the Linux board. Again nothing in the core changes.

- **+** Reflexes stay local and native in every topology; the ESP32 footprint is the same as option A.
- **+** Behaviour lives above a protocol that is already specified, versioned and fixture-tested, and can be written in TypeScript or Java without touching hardware.
- **+** One host simulator (`host` backend + P01 toy simulator) tests the core and the brain without hardware.
- **+** Moving from ESP32 to Pi becomes "add a backend and change where the brain is deployed", not a rewrite.
- **−** Two layers to maintain, and two languages (C++ below the protocol, the brain's language above).
- **−** The `linux` backend is real work (audio latency on ALSA, display over spidev or DRM, GPIO permissions).
- **−** On a Pi a single-process design would be marginally faster than loopback WebSocket; measured cost should be well under the 2 s turn budget, but it needs a number.

## Comparison

| | A. C++ HAL | B. Protocol only | C. Script runtime | **D. Layered** |
|---|---|---|---|---|
| ESP32 RAM and CPU | Best | Good (thin body) | Worst | Best |
| Reflex latency, offline safety | Local | Network-bound | Local but GC risk | Local |
| Reuse when board changes | Core reused | Brain reused | All reused (if runtime ports) | Core and brain reused |
| Moving the brain into the toy | Not addressed | Yes | Partly | Yes, same protocol |
| Owner's languages (Java/TS) | No | Yes | Yes (TS) | Yes above the protocol |
| Desktop testability | Good | Very good | Good | Very good |
| Up-front effort | Medium | Low–medium | High, uncertain | Medium |
| Risk | Low | Safety regressions | Toolchain and memory | Low |

## Decision (proposed)

Adopt **option D**.

1. **HAL.** Define the interfaces below in a header-only `toy-hal` library with no platform headers. Each interface is small, non-blocking or explicitly bounded, and returns errors instead of aborting.
   - `Clock` (monotonic ms, advisory wall time), `Storage` (atomic blob put/get/delete, for the turn queue and credentials), `Transport` (connect, send text/binary, receive, state), `Mic` (start/stop, read PCM16 at an advertised rate), `Speaker` (start/stop, write PCM16, volume), `Eyes` (set expression/frame, brightness), `Inputs` (squeeze, stop, mute, shutter events), `Motor` (set position, disable), `Camera` (capture one JPEG, refuse if shutter closed), `Power` (battery, temperature, throttle hint).
   - Capabilities (sample rate, half/full duplex, display size, camera model) are reported by the backend and copied into P01 `hello`, so the brain adapts without a hardware switch.
2. **Core.** Implement P04's state machine, turn queue and P01 client against the HAL only. Enforce it in CI: the core must compile with the `host` backend and no ESP-IDF or Linux headers on the include path.
3. **Backends.** `host` first (with P01 fixtures), then `esp32` for the XIAO, then `linux` when a Pi or other Arm board is chosen. The existing `bench/voice-eval` drivers are a reference for the `esp32` backend.
4. **Brain placement is deployment config,** not code: a URL in the core's settings (`wss://house.local/v1/device`, `ws://127.0.0.1:…`, or `uart:/dev/ttyACM0`).
5. **Brain language is not fixed by this ADR.** The master plan says Python/FastAPI for the house; the owner may choose TypeScript or Java instead, since only the P01 contract binds it.

## Consequences

- P04's "portable state machine" becomes a hard rule with a CI check, and P01's protocol becomes the only way behaviour reaches hardware.
- On-device speech on the ESP32 (the voice-eval bench) is a brain function. If it ships, it sits behind the same `turn`/`reply` messages as a local brain on the ESP32, not inside the core.
- A Pi toy needs extra work outside the HAL: boot time, read-only root or A/B updates, power-loss recovery and thermals. These stay open items in the journal.
- Revisit this ADR if the `linux` backend cannot meet the stop-to-silence and touch-to-eye targets, or if a single-board Linux toy makes the ESP32 obsolete and a native C++ core turns out to be more burden than benefit (then option B on Linux alone becomes reasonable).

## Validation

- Same P01 golden fixtures pass against the core on `host`, `esp32` and `linux` backends.
- Measure on each backend: squeeze-to-eyes, stop-to-silence, dropped audio frames, and the extra latency of loopback P01 on a Pi versus the house.
- The naming scenario runs unchanged in T1 and T2 with only the brain URL changed.
