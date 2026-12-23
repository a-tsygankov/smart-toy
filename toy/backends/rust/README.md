# toy-sim-rs: the simulator in Rust, with no browser

A native window around the same toy as in the other simulators. The toy's C++ is compiled to WebAssembly and runs inside this program ([ADR 0016](../../../docs/adr/0016-a-desktop-simulator-in-rust.md)).

## Build and run (macOS)

```bash
brew install cmake ninja llvm lld wasi-libc wasi-runtimes
cargo run --release --manifest-path toy/backends/rust/Cargo.toml
```

Run it from the repository root: memories go to `.toy-sim-rs/` in the folder you start it from. `cargo` builds the WebAssembly by itself.

Speech recognition and the neural voices are the ones of `toy-sim`, found in `.toy-sim/` here or in a folder above (`toy/tools/get-stt.sh`, `toy/tools/get-tts.sh`). Without them, type what the child says; a macOS voice speaks.

The first time you hold the talk button, macOS asks whether the terminal app may use the microphone.

## Options

| Option | What it does |
|---|---|
| `--data DIR` | where the memories are, `.toy-sim-rs` by default |
| `--models DIR` | the folder with recognition and voices |
| `--local-llm auto\|off\|URL` | a model server on this computer; `auto` tries `TOY_LLAMACPP_URL`, then `http://127.0.0.1:8080` |
| `--local-model NAME` | the model to ask that server for |
| `--offline` | no model at all, only the toy's own rules |
| `--say WORDS` | no window: says it to the toy and prints the talk; repeat for more turns |
| `--hear FILE` | no window: the toy hears a WAV file (16 kHz, mono, 16-bit) |

Model keys come from the environment, then `cloud-secrets.local.env`, then `setup-secrets.local.ps1`, as in `toy-sim`. A `op://` reference is not a key: start the program through `op run`.

## Parts

| File | What it does |
|---|---|
| `host.rs` | runs the WebAssembly: threads, the small part of WASI it needs, the host calls |
| `toy.rs` | the toy's exported functions as Rust methods |
| `session.rs` | ticks the toy, moves its sound, saves what it says to save |
| `app.rs`, `runs.rs` | the window, and its panel for written conversations |
| `look.rs` | colours, icons and controls, like those of `sim-ui` |
| `fur.rs`, `fur.wgsl` | Trumbo's coat on the graphics chip: Metal, Vulkan or DirectX (from `web/public/fur.js`) |
| `audio.rs`, `voice.rs`, `sherpa.rs` | speaker and microphone, voices, recognition |
| `net.rs`, `secrets.rs`, `store.rs`, `settings.rs` | requests, keys, files, choices |

## Tests

```bash
cd toy/backends/rust && cargo test -- --include-ignored
```

`--include-ignored` adds the test that needs the downloaded models. The window's tests press its real buttons without a screen; set `TOY_PICTURES=DIR` to keep pictures of it. They draw with the graphics chip, so they need one.
