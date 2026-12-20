# ADR 0005 · The round-screen ESP32 as a front end for the simulator on the laptop

- **Status:** Proposed (December 20, 2026). Work has started on the recommended option because three threads build it in parallel; the owner can still change it.
- **Deciders:** project owner
- **Related:** [front link v1 spec](../protocols/front-link-v1.md), [schema](../../contracts/front-link-v1.schema.json), [ADR 0001 HAL](0001-hardware-abstraction-layer.md), [ADR 0002 simulator](0002-toy-simulator.md), [architecture handoff §10](../handoffs/architecture.md), [voice bench on the same board](../../bench/voice-eval/README.md)

## Context

The owner wants the existing round-screen ESP32 board, possibly mounted in an existing minion-like toy with some mechanical parts, to act as the **front side** of the simulator running on the laptop, with voice streamed both ways. It needs a new character (a minion eye that can also show system information and text), Wi-Fi, a way to find and connect to the simulator, and an audio protocol.

What exists:

- **The board** is the Waveshare ESP32-S3-Touch-AMOLED-1.75: ESP32-S3R8 (8 MB PSRAM, 16 MB flash), 466×466 round AMOLED (CO5300, QSPI), CST9217 touch, ES8311 output codec with an MX1.25 speaker connector, ES7210 ADC with two microphones, QMI8658 IMU, PCF85063 RTC, AXP2101 power chip with a battery connector, PWR and BOOT keys, and a 2.54 mm header with three free GPIOs and a UART ([Waveshare docs](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75)). The [voice bench](../../bench/voice-eval/README.md) already runs its display and both codecs at 16 kHz full duplex. No speaker was attached when it was measured.
- **The simulator** (`toy-sim`, ADR 0002) runs the portable C++ core and the local brain against the HAL in `toy/hal/include/toy/hal/hal.hpp`. Its face is drawn by `FaceRenderer` implementations in `toy/core`, which are portable C++17 with no platform headers and take a small `EyePose` (expression, mood, gaze, blink, mouth, tint).
- **P01** (toy ↔ house WebSocket) is specified in the plan but not written. ADR 0001 decided that in the product the core runs on the toy and talks P01 to the brain (topology T1).

## Options

### A. Front end over Wi-Fi, core and brain on the laptop; the device draws the face (recommended)

`toy-sim` gets a `remote` board: its `Mic`, `Speaker`, `Eyes`, `Inputs`, `Motor` and `Power` are the device on the other end of a WebSocket. The device streams 16 kHz PCM up and down, sends touches and sensor events, and draws the face itself from `eye`/`scene` messages using the same `toy/core` renderers. It keeps three reflexes: a stop flushes its speaker at once, it animates blink, gaze and the mouth (from the audio it is playing) between messages, and it shows its own status screens without the laptop.

- **+** Matches the ask: the whole toy (core, brain, LLM, recogniser, voices) keeps running and being debugged on the laptop; the device is a thin, replaceable front.
- **+** Small firmware: Wi-Fi, a WebSocket client, two audio paths, touch, the renderers. No speech or dialogue on the ESP32.
- **+** Low bandwidth (about 256 kbit/s each way while talking, a few hundred bytes for the face) and a smooth face whatever the Wi-Fi does, because animation is local. The mouth is in sync with what the child hears.
- **+** The new character is written once as a `FaceRenderer` and runs in the simulator window, the browser build and the device.
- **−** Behaviour reaches the hardware through a network hop, which ADR 0001 rejected for the product (option B there). Acceptable here because this is a development front end; stop stays local.
- **−** Needs a laptop on the same network for anything to happen.

### B. Pixel streaming: the device is a dumb screen and audio card

The laptop renders frames (as `Eyes::present` already receives them) and sends them, compressed, with the audio.

- **+** No renderer on the device; any character, including the 3D simulator companions, shows at once.
- **−** A 466×466 RGB565 frame is 434 KB; even with compression, a smooth face needs megabits per second and a JPEG or LZ4 decoder racing the audio on the S3. Wi-Fi hiccups freeze the face and the mouth drifts from the voice.
- Kept as a possible later debug mode (`frame` messages), not the main path.

### C. Move the toy core onto the ESP32 now, speak P01 to a brain on the laptop

ADR 0001's product topology T1.

- **+** The final architecture; reflexes fully local.
- **−** Needs the P01 client, the `esp32` HAL backend, storage and the turn queue on the board before anything works, and splits the brain out of `toy-sim`. Weeks more than A, and it does not give the owner a working front end soon.
- Planned as the follow-up: A's audio frames and face vocabulary are written so they carry into P01.

### D. USB tether instead of Wi-Fi

The same messages over USB serial (or the board as a USB audio device).

- **+** No Wi-Fi setup, lowest latency.
- **−** A cable into a toy with moving parts; the owner asked for Wi-Fi. Kept as a possible transport fallback for the bench, since the messages do not depend on the socket.

## Decision (proposed)

Adopt **A**, with the protocol in [front link v1](../protocols/front-link-v1.md):

1. **Transport.** The laptop is the WebSocket server (`ws://<laptop>:8765/v1/device`), the device the client, as in P01. `hello` carries `role: "front"`, the display, audio format and capabilities; the laptop answers `welcome` or `error` (`upgrade_required`, `bad_token`, `busy`).
2. **Wi-Fi provisioning.** Improv Wi-Fi over the USB serial port (browser via ESP Web Tools, or a laptop script), stored in NVS with the laptop address and a pairing token. A SoftAP page later; BLE not now.
3. **Discovery.** Stored host, then a UDP beacon/probe on port 47800; mDNS `_smarttoy._tcp` as an optional addition.
4. **Audio.** PCM16LE, mono, 16 kHz, 20 ms frames (640 bytes) with a 4-byte header (kind, flags, sequence) in both directions. Mic frames only while the laptop has the mic on and mute is off. The laptop keeps at most 300 ms queued on the device; the device prebuffers 60 ms and reports `speaker_status` every 100 ms so the laptop's `Speaker::pending()` and mouth timing stay right. Opus in v1.1.
5. **Face.** `eye` (style, expression, mood, gaze, tint, brightness), `scene`, `caption` and `sysinfo` messages, sent on change; the device renders with `toy/core`. The minion eye is a new `FaceRenderer` (`GoggleEyeRenderer`, style `eye`, `minion` accepted as an alias) driven only by `EyePose`; `sysinfo` and `text` map to `ToyCore::showPage` and `showText`, drawn inside the eye.
6. **Inputs and mechanics.** Touch and BOOT give squeeze, a double tap gives stop, IMU gestures are reported for later. Each mechanical part is a named `motor:<id>` or `led:<id>`; the device stops all motors on stop, link loss and heat.
7. **Shared code.** One C++ codec for both ends in `toy/link` (`toy::link`), tested against the fixtures in `contracts/fixtures/front-link/`.

## Phased plan

| Phase | What | Who (thread) | Done when |
|---|---|---|---|
| 0 | This ADR, the spec, schema and fixtures | link plan | merged; the other threads build to it |
| 1a | `toy/link` codec + `toy-sim --device`: WebSocket server, UDP beacon, `remote` board (mic, speaker with pacing, inputs, power), face forwarding, a fake-device test in CI | laptop bridge | the fixture sessions replay green; the window shows "device connected" |
| 1b | Firmware for the AMOLED-1.75: Improv provisioning, discovery, WebSocket client, 16 kHz mic up and speaker down, touch inputs, local stop, status screens, `toy/core` renderers on the QSPI panel | ESP32 firmware | the introduction scenario runs with the child talking to the board |
| 1c | The minion eye: `FaceRenderer` style `eye` in `toy/core`, sleepy/listening/thinking/talking and moods, system-info and text pages, pupil reacting to the voice, simulator preview | eye character | renders in `toy-sim` and on the board at ≥ 20 fps |
| 2 | Measure on the board (latency table in the spec §5, frame rate, Wi-Fi drops, heat); servo on a header GPIO; IMU gestures; battery from the AXP2101 | firmware + bridge | numbers in the journal, labelled *board* |
| 3 | Opus, mDNS, SoftAP fallback, `wss://` with a pinned certificate, full duplex with echo cancellation (ES7210 reference channel + ESP-SR AFE) and barge-in | later | as needed |
| 4 | Core on the device, P01 to the brain (ADR 0001 T1) | later | the same scenario runs with the laptop only as the brain |

## Consequences

- `toy-sim` gains a third kind of board next to the SDL window and headless runs; nothing in the core or the brain changes for phase 1, except an optional hook that lets the remote board receive the face parameters instead of pixels.
- The handoff's note that the AMOLED-1.75 "stays untouched for Siri-Tiri" no longer holds: flashing this firmware replaces whatever is on the board. Back up or note the current firmware first (`esptool.py read_flash`), so it can be restored.
- The board has no speaker attached yet: an 8 Ω (or 4 Ω) speaker of 1–3 W with an MX1.25 2-pin plug is needed for the downlink.
- Plain `ws://` carries the child's voice unencrypted on the home network during development. It never leaves the network; `wss://` is phase 3 and is required before the toy is used away from the bench.

## Open questions for the owner

- Which mechanical parts the minion toy has (eyelid, arms, goggle light?) and how they are driven; each becomes a named motor or light without a protocol change.
- Whether the board's current firmware (Siri-Tiri) must be kept; if so, buy a second board or keep a flash backup.
