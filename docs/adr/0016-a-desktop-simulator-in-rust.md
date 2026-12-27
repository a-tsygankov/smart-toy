# ADR 0016: A desktop simulator in Rust, with no browser

Status: Accepted (asked for December 23, 2026: everything in Rust, no browser at all)

## Context

The two simulators show the same web page. `toy-sim` is C++ and opens a browser on the PC; the hosted one is the toy compiled to WebAssembly inside a browser tab. The request was a local simulator in Rust that reuses the WebAssembly code and needs no browser.

## Options

| Option | For | Against |
|---|---|---|
| A. The hosted page in a Rust window with a web view | least work, same look | a web view is a browser |
| B. Run the hosted `.wasm` as it is | no second build | Emscripten's module needs its JavaScript: threads, requests, voice and clock are all calls into the page |
| C. Rewrite the toy in Rust | one language | two toys that drift apart; the C++ one must stay for the ESP32 |
| **D. The same C++ compiled for WASI, run inside the Rust program** | the same toy, no JavaScript, a small list of host calls | a second WebAssembly build and a second window to look after |

## Decision

Option D: [`toy/backends/rust`](../../toy/backends/rust/README.md).

- **One toy.** `web_main.cpp` builds for both. Under Emscripten it is what it was; for WASI its requests, recognition, voice and clock are the seven imports in `wasi_host.hpp`.
- **Threads.** Each thread of the toy is a thread of the program with its own instance over one shared memory (`wasi-threads`).
- **The toy is boxed in.** It gets a clock, random numbers and a place to print. It has no files and no network; Rust does those and checks each request against the same list of providers as the other simulators.
- **Trumbo's fur** is drawn by the graphics chip through wgpu (Metal on a Mac, DirectX 12 on Windows, Vulkan elsewhere), a port of the hosted page's `fur.js`. The toy gives the pose. Smooth skin, the other characters and a computer with no graphics chip, or one that only imitates it on the processor (Windows in a virtual machine), get the picture the toy draws on the processor.
- **The window** is egui, laid out like the other simulators. On Windows without a graphics chip the program paints it itself, and only what changed: the chip Windows imitates draws every point of the window again for each picture, which took 1.8 cores instead of 0.4. Sound is cpal. Recognition and the neural voice are the sherpa-onnx files `toy-sim` downloads, with macOS voices as the other choice.
- **Open to tests on request.** `--control PATH` lets another program of the same user type, talk and read the conversation through a Unix socket. It is off by default, and never a network port: any web page can send to one.
- **Its own memories**, in `.toy-sim-rs`. It never touches those of `toy-sim`.

`toy-sim` stays the full simulator, and the hosted one is unchanged.

## Consequences

- A change in the toy's C++ reaches all three simulators. A change in the page (`sim-ui`) does not reach this window: the layout (`look.rs`, `app.rs`) and the fur (`fur.wgsl`) are second copies to keep alike.
- From 0.2.0 it has the settings and the memory panel of `toy-sim`. A toy saved in one opens in the other: both ask the same `StateDesk`.
- Not here yet: choosing a model server in the window, sending marks to reviewers, own conversations, stroking the fur with the pointer, the flat characters (JavaScript), Piper, tiny-voca and singing voices, talking without a squeeze, the ESP32 front end and the performance page.
- The WASI build has no C++ exceptions, so the brain's code must not depend on them.
- Built and tried on macOS, and on Windows 11 for ARM in virtual machines without the speech models: one without a graphics chip, one that reaches the Mac's (UTM's experimental DirectX driver). Nobody has run it on Linux or on a Windows PC.
