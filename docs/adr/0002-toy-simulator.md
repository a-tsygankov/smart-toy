# ADR 0002 · How to simulate the toy's hardware

- **Status:** Accepted (December 14, 2026). The owner chose option A.
- **Deciders:** project owner
- **Related:** [ADR 0001 HAL](0001-hardware-abstraction-layer.md), [P01 contracts and simulator](../superpowers/plans/packages/01-contracts.md), [P04 device](../superpowers/plans/packages/04-device.md), [P08 delivery](../superpowers/plans/packages/08-delivery.md), [P09 simulator plan](../superpowers/plans/packages/09-simulator.md), [toy/README](../../toy/README.md)

## Context

ADR 0001 puts a portable C++ toy core over HAL interfaces (`Clock`, `Storage`, `Transport`, `Mic`, `Speaker`, `Eyes`, `Inputs`, `Motor`, `Camera`, `Power`) with `esp32`, `linux` and `host` backends. The owner wants a software simulator of the toy with:

- a configurable display: resolution, round or rectangular, scale;
- mechanics: squeeze, stop, mute, shutter, ear servo position, battery and temperature;
- speaker and microphone through the computer's audio, plus WAV files for repeatable tests;
- a way to cover the target platforms (Linux, Raspberry Pi/Arm, ESP32).

The owner develops on Windows (`C:\Workspaces\smart-toy`) and works mainly in Java and TypeScript. The owner's first idea was a VM or WSL2.

One thing shapes every option: **no emulator simulates the toy's peripherals.** QEMU and VMs emulate a CPU and a computer, not a GC9A01 round LCD, a PDM mic, a MAX98357A amp, an FSR or a servo. Someone has to write the fake peripherals either way. The question is where they live and how many layers sit between the developer and them.

## Options

### A. Native desktop simulator backend (`sim`, SDL2)

The toy core plus a `sim` HAL backend, built as one desktop program with CMake. SDL2 opens a window that draws the eyes framebuffer at any resolution, with a round or rectangular mask and a zoom factor. Beside it, a control strip shows the ear servo angle, battery, temperature, state and connection. Keyboard and mouse drive the inputs (hold space to squeeze, S to stop, M to mute, C for shutter). SDL audio plays the speaker and records the microphone. WAV files can replace either side, and a scripted event file replays the same session for tests.

- **+** Runs directly on Windows (MSVC or MinGW), Linux, macOS and inside WSL2 (WSLg gives it a window and audio). No VM to maintain.
- **+** Same core source as the toy, debuggable in Visual Studio, VS Code or CLion, starts in a second.
- **+** It is the `host` backend ADR 0001 already plans; the same backend runs headless in CI.
- **+** SDL2 also builds for the browser with Emscripten, so option D stays open at low cost.
- **−** It does not exercise the `esp32` or `linux` drivers, I²S timing, SPI frame rate or real acoustics. Those still need a board.

### B. WSL2 or a VM running the `linux` backend

Run the real `linux` backend (ALSA, DRM/spidev, libgpiod, V4L2) inside WSL2 or a Hyper-V/VirtualBox VM.

- **+** Exercises the Linux build, packaging and services.
- **−** Inside a VM the backend has no spidev display, no GPIO lines and no servo. You would need fake devices (`gpio-sim`, a virtual framebuffer, a fake SPI LCD), which WSL2's stock kernel does not ship. That is option A again, one layer deeper.
- **−** It is x86_64, not Arm, so it does not test the Pi binary.
- **−** Audio and display pass through WSLg or VM drivers; latency numbers would describe the VM, not the toy.

### C. Emulators for the real targets: QEMU for Arm/Pi, Espressif QEMU or Wokwi for ESP32

- **QEMU user mode (`qemu-aarch64` via binfmt, Docker `--platform linux/arm64`)** runs Arm64 Linux binaries on a PC. Good for building and unit-testing the Arm build in CI. No peripherals.
- **QEMU system mode (`raspi3b`/`virt` machines)** boots a Pi OS image. Slow, no SPI LCD, no I²S, no GPIO worth using. Useful only for boot and update experiments.
- **Espressif QEMU** runs ESP32 and ESP32-S3 firmware with a virtual RGB panel (`esp_lcd_qemu_rgb`) and Ethernet instead of Wi-Fi. No I²S, PDM mic or camera.
- **Wokwi** simulates ESP32-S3 boards with displays, buttons and servos in VS Code and CI. No microphone or I²S speaker path, and VS Code/CI use needs a license.

- **+** Runs the actual target binaries; catches toolchain, boot, memory and Arm-specific bugs.
- **−** None of them can simulate the toy's audio, and most cannot draw the round eyes. They complement A; they cannot replace it.

### D. Browser simulator (core to WebAssembly, TypeScript UI)

Compile the core with Emscripten and a `web` HAL backend: canvas for the eyes, WebAudio for the mic and speaker, a TypeScript control panel.

- **+** The UI is in the owner's language; the simulator is a link anyone in the family can open, including on a phone.
- **+** The browser's WebSocket reaches the house brain directly.
- **−** Emscripten toolchain, threading limits (SharedArrayBuffer needs cross-origin isolation), and browser audio latency make it a worse place to debug the core than a native program.
- **−** A second backend to keep in step with `sim`.

## Comparison

| | A. Native `sim` | B. WSL2 / VM | C. Emulators | D. Browser |
|---|---|---|---|---|
| Configurable round/rect display | Yes | Only with fake devices | Wokwi/QEMU panel, fixed parts | Yes |
| Mechanics (squeeze, servo, battery, heat) | Yes | Only with fake devices | Wokwi: buttons/servo | Yes |
| Speaker and microphone | Host audio + WAV | Via WSLg/VM audio | No | WebAudio |
| Runs on Windows as-is | Yes | Needs WSL2/VM | Docker/QEMU/VS Code | Yes |
| Tests Arm / ESP32 binaries | No | No (x86) | Yes | No |
| Debugging the core | Best | Good | Hard | Fair |
| Effort | Low–medium | Medium–high | Medium per target | Medium–high |

## Recommendation

**A as the simulator, with C added to CI later.** Build the native `sim` backend now: it gives the display, mechanics and audio the owner asked for, on Windows, with the core's real code. Then add `qemu-aarch64` unit tests of the Arm build and an Espressif QEMU boot test of the ESP32 build to CI once those backends exist. A browser build (D) can follow from the same SDL2 code if a shareable link becomes useful. A VM (B) adds a layer without adding fidelity.

## Decision

Adopt **option A**: a native desktop `sim` backend built on SDL2.

1. The simulator lives in `toy/backends/sim` and links the same `toy-core` library as the boards. The core and HAL headers must build without SDL or any platform header.
2. The display is configured at launch (`--width`, `--height`, `--shape round|rect`, `--scale`) and can be toggled while running. The core draws into the framebuffer size and shape the backend reports, as it will on the GC9A01 or any other panel.
3. Inputs come from the keyboard and mouse; battery and temperature are adjustable; the ear servo angle is shown on a side panel. Audio uses the PC's default microphone and speaker, or WAV files.
4. A headless mode with a virtual clock and an event script runs the same code in CI with no window or sound card.
5. Later, when the `linux` and `esp32` backends exist, add `qemu-aarch64` unit tests and an Espressif QEMU boot test to CI (option C). A browser build (option D) stays possible from the SDL2 code.
