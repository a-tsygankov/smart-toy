# toy-sim-rs: the simulator in Rust, with no browser

A native window around the same toy as in the other simulators. The toy's C++ is compiled to WebAssembly and runs inside this program ([ADR 0016](../../../docs/adr/0016-a-desktop-simulator-in-rust.md)).

## Build and run (macOS)

```bash
brew install cmake ninja llvm lld wasi-libc wasi-runtimes
cargo run --release --manifest-path toy/backends/rust/Cargo.toml
```

On Linux, unpack [wasi-sdk](https://github.com/WebAssembly/wasi-sdk) and set `WASI_SDK_PATH`, or set `TOY_HOST_WASM` to a `toy-host.wasm` built on a Mac (only the second was tried, on Debian 13). It also needs `clang libclang-dev cmake pkg-config libasound2-dev`.

Run it from the repository root: memories go to `.toy-sim-rs/` in the folder you start it from. `cargo` builds the WebAssembly by itself.

Speech recognition and the neural voices are the ones of `toy-sim`, found in `.toy-sim/` here or in a folder above (`toy/tools/get-stt.sh`, `toy/tools/get-tts.sh`). Without them, type what the child says; a macOS voice speaks.

The first time you hold the talk button, macOS asks whether the terminal app may use the microphone.

## Options

| Option | What it does |
|---|---|
| `--data DIR` | where the memories are, `.toy-sim-rs` by default |
| `--models DIR` | the folder with recognition and voices |
| `--local-llm auto\|off\|URL` | model servers on this computer; `auto` tries llama.cpp (`TOY_LLAMACPP_URL` or `http://127.0.0.1:8080`) and Ollama (`TOY_OLLAMA_URL` or `http://127.0.0.1:11434`); anything else wins over the choice saved in the window for this run |
| `--local-model NAME` | the model to ask that server for |
| `--offline` | no model at all, only the toy's own rules |
| `--say WORDS` | no window: says it to the toy and prints the talk; repeat for more turns |
| `--hear FILE` | no window: the toy hears a WAV file (16 kHz, mono, 16-bit) |
| `--control PATH` | other programs of the same user can talk to the toy through a socket at `PATH`; off by default (macOS and Linux) |

Model keys come from the environment, then `cloud-secrets.local.env`, then `setup-secrets.local.ps1`, as in `toy-sim`. A `op://` reference is not a key: start the program through `op run`.

## What the window has

As in `toy-sim`: voices with favourites, Trumbo and Piko, the drawn faces on six screens, a pretend battery, temperature, camera shutter, shake and long hold, the language model on and off, the toy's memory as a file (save, load, bring back, start over) and in numbers, the marks it learns from, written conversations, and hints in English or Russian.

A toy saved here opens in the other simulators, and theirs open here.

**Change model**, in the settings and under the LLM light, says which default model to ask first, or connects a server of your own with the OpenAI-style API (llama.cpp, Ollama, LM Studio, vLLM). It works from the next turn on and is kept in `llm.json` in the data folder, the same file as in `toy-sim`. The file may hold the server's key: on macOS and Linux only you can read it, on Windows whoever may read the data folder. The window and the toy never see the key. With your own server chosen nobody else is asked.

Still only in `toy-sim` or the hosted simulator: talking without a squeeze, stroking the fur, Bubo and Pip, singing, Piper and tiny-voca voices, the performance page, a real board, sending marks to reviewers, and own or saved conversations.

## Talking to it from another program

`--control PATH` is for tests and measurements: it works while the window is open, and needs no mouse. One JSON object a line, named as in [sim-ui-v1](../../../docs/protocols/sim-ui-v1.md):

| Message | What |
|---|---|
| `{"t":"say","text":"Привет"}` | as if the child said it |
| `{"t":"talk","on":true}` | squeezes the paw and listens; `false` lets go, and so does leaving |
| `{"t":"stop"}` | stops the toy |

Back come `{"t":"line","n":1,"who":"toy","text":"…"}` for the conversation so far and each new line (`who`: `toy`, `child`, `llm`), and `{"t":"error","text":"…"}` for a message that makes no sense. Whoever connects can read the conversation and turn the microphone on, so only the user who started the simulator may (file mode 0600). It is a file and not a port because any web page can send to a port of this computer.

```bash
echo '{"t":"say","text":"Привет"}' | nc -U -w 10 PATH
```

## Parts

| File | What it does |
|---|---|
| `host.rs` | runs the WebAssembly: threads, the small part of WASI it needs, the host calls |
| `toy.rs` | the toy's exported functions as Rust methods |
| `session.rs` | ticks the toy, moves its sound, saves what it says to save |
| `app.rs`, `runs.rs` | the window, and its panel for written conversations |
| `knowledge.rs` | the panel "Memory and marks": what the toy knows, the toy as a file, its marks |
| `hints.rs` | the hints over the controls, read from `toy-hints.js` and `hint-words.ts` of the other simulators |
| `look.rs` | colours, icons and controls, like those of `sim-ui` |
| `fur.rs`, `fur.wgsl` | Trumbo's coat on the graphics chip: Metal on a Mac, DirectX 12 on Windows, Vulkan elsewhere (from `web/public/fur.js`) |
| `plain.rs`, `paint.rs` | the window on Windows without a graphics chip: painted on the processor, only the parts that changed |
| `audio.rs`, `voice.rs`, `sherpa.rs` | speaker and microphone, voices, recognition |
| `control.rs` | the socket for other programs |
| `net.rs`, `secrets.rs`, `store.rs`, `settings.rs` | requests, keys, files, choices |

## Tests

```bash
cd toy/backends/rust && cargo test -- --include-ignored
```

`--include-ignored` adds the test that needs the downloaded models. The window's tests press its real buttons without a screen; set `TOY_PICTURES=DIR` to keep pictures of it. They draw with the graphics chip if there is one. On Windows without a chip add `-- --test-threads=1` when you keep pictures: its imitation (`d3d10warp.dll`) can crash when several windows are read at once.
