//! Builds the toy's C++ to WebAssembly and the bindings to sherpa-onnx.
//!
//! `TOY_HOST_WASM=/path/to/toy-host.wasm` uses a module built before.

use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

fn main() {
    let out = PathBuf::from(env::var("OUT_DIR").expect("cargo sets OUT_DIR"));
    let here =
        PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("cargo sets CARGO_MANIFEST_DIR"));
    let toy = here
        .join("../..")
        .canonicalize()
        .expect("toy/ is two folders up");

    println!("cargo:rerun-if-env-changed=TOY_HOST_WASM");
    println!("cargo:rerun-if-env-changed=WASI_SDK_PATH");
    let wasm = match env::var_os("TOY_HOST_WASM") {
        Some(path) => PathBuf::from(path),
        None => build_wasm(&toy, &out.join("wasm")),
    };
    println!("cargo:rerun-if-changed={}", wasm.display());
    println!("cargo:rustc-env=TOY_HOST_WASM_FILE={}", wasm.display());

    let header = toy.join("backends/sim/third_party/sherpa-onnx/c-api.h");
    println!("cargo:rerun-if-changed={}", header.display());
    bindgen::Builder::default()
        .header(header.display().to_string())
        .dynamic_library_name("Sherpa")
        .dynamic_link_require_all(true)
        .allowlist_function("SherpaOnnx(Create|Destroy)Offline(Recognizer|Stream|Tts)")
        .allowlist_function("SherpaOnnxDestroyOffline(RecognizerResult|TtsGeneratedAudio)")
        .allowlist_function("SherpaOnnxAcceptWaveformOffline")
        .allowlist_function("SherpaOnnxDecodeOfflineStream")
        .allowlist_function("SherpaOnnxGetOfflineStreamResult")
        .allowlist_function("SherpaOnnxOfflineTtsGenerateWithConfig")
        .generate_comments(false)
        .derive_default(true)
        .generate()
        .expect("bindings to sherpa-onnx (needs libclang)")
        .write_to_file(out.join("sherpa.rs"))
        .expect("OUT_DIR is writable");
}

fn build_wasm(toy: &Path, build: &Path) -> PathBuf {
    for part in [
        "CMakeLists.txt",
        "cmake",
        "hal",
        "core/src",
        "core/include",
        "brain/src",
        "brain/include",
        "bridge/src",
        "bridge/include",
        "backends/shared",
        "backends/web/src",
        "backends/sim/src/sim_board.cpp",
        "backends/sim/src/sim_board.hpp",
    ] {
        println!("cargo:rerun-if-changed={}", toy.join(part).display());
    }
    run(Command::new("cmake")
        .arg("-S")
        .arg(toy)
        .arg("-B")
        .arg(build)
        .arg("-DTOY_BUILD_WASI=ON")
        .arg("-DCMAKE_BUILD_TYPE=Release")
        .arg(format!(
            "-DCMAKE_TOOLCHAIN_FILE={}",
            toy.join("cmake/wasi-threads.cmake").display()
        )));
    run(Command::new("cmake")
        .arg("--build")
        .arg(build)
        .arg("--parallel"));
    build.join("toy-host.wasm")
}

fn run(command: &mut Command) {
    let status = command
        .status()
        .unwrap_or_else(|e| panic!("cannot run {command:?}: {e}"));
    assert!(
        status.success(),
        "{command:?} failed; see toy/backends/rust/README.md for what it needs"
    );
}
