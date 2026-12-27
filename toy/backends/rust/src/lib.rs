//! The smart toy's simulator in Rust (ADR 0016).
//!
//! The toy itself (core and brain, C++) runs as WebAssembly inside this
//! program. Everything around it is Rust: the window, sound, speech
//! recognition, the voice, storage and requests to language models. There is
//! no browser and no web page.

pub mod app;
pub mod audio;
#[cfg(unix)]
pub mod control;
pub mod fur;
mod hints;
pub mod host;
mod knowledge;
pub mod look;
mod model_panel;
pub mod models;
pub mod net;
#[cfg(any(windows, test))]
mod paint;
#[cfg(windows)]
mod plain;
pub mod runs;
pub mod secrets;
pub mod session;
pub mod settings;
pub mod sherpa;
pub mod store;
pub mod toy;
pub mod voice;
