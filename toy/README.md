# Toy core and hardware simulator

The portable toy core ([ADR 0001](../docs/adr/0001-hardware-abstraction-layer.md)) and the desktop simulator backend ([ADR 0002](../docs/adr/0002-toy-simulator.md)). Plan and next phases: [P09](../docs/superpowers/plans/packages/09-simulator.md).

```
toy/
  hal/include/toy/hal/hal.hpp   HAL interfaces (no platform headers)
  core/                         toy core: state machine, reflexes, eye renderer
  backends/sim/                 simulator backend + toy-sim executable (SDL2)
  tests/                        core tests and headless scripts
```

## Build on Windows

Needs Visual Studio 2022 with the "Desktop development with C++" workload (it includes CMake). CMake downloads and builds SDL2 the first time if it is not installed.

```bat
cd C:\Workspaces\smart-toy
cmake -S toy -B build\toy
cmake --build build\toy --config Release
ctest --test-dir build\toy -C Release --output-on-failure
build\toy\Release\toy-sim.exe --preset gc9a01 --scale 2
```

## Build on Linux or WSL2

```bash
sudo apt install build-essential cmake libsdl2-dev   # or let CMake download SDL2
cmake -S toy -B build/toy -DCMAKE_BUILD_TYPE=Release
cmake --build build/toy
ctest --test-dir build/toy --output-on-failure
./build/toy/toy-sim --preset gc9a01
```

On WSL2 the window and sound go through WSLg (Windows 11). A headless-only build without SDL: `-DTOY_SIM_WINDOW=OFF`.

## Using the simulator

The toy's screen is on the left, its state on the right.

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
| Esc | Quit |

Until the toy talks to a brain over P01 (P09 phase 2), it plays each turn back to you, so you can hear the microphone → speaker path.

### Options

```
--preset gc9a01|amoled175|st7789|square240|pi-hdmi
--size 240x240  --shape round|rect  --scale 2
--mic device|tone|silence   --mic-wav input.wav   --speaker-wav out.wav
--script events.txt   --status   --storage DIR   --no-sound
--headless   --duration MS   --screenshot frame.png
```

`toy-sim --help` lists them all. The turn counter and other stored blobs live in `.toy-sim/` (`--storage ""` keeps them in memory).

### Scripts and headless runs

A script is a list of `<ms> <command> [arg]` lines, used by CI and for repeatable demos:

```
200   squeeze 1100      # hold for 1.1 s (or squeeze_down / squeeze_up)
1600  temp 62           # also: battery N, charging 0|1
1700  shape rect        # also: resize 320x240
1800  screenshot a.png
2500  stop              # also: mute_on/off, shutter_close/open, quit
```

`--headless` runs without a window or sound card on a virtual clock, as fast as the CPU allows, and prints a `summary` line at the end. See `tests/scripts/` for examples.

## Rules for the core

- `toy/core` includes only `toy/hal/hal.hpp` and the C++ standard library. No SDL, ESP-IDF or Linux headers; CI builds it without them.
- The core must not block; backends report capabilities (display size and shape, sample rate) and the core adapts.
- Simulator results are *simulated* evidence. They do not prove I²S timing, SPI frame rate, acoustics in the plush, servo load or temperatures.
