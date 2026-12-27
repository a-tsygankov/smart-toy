//! Speech recognition (Parakeet) and the Supertonic voices through sherpa-onnx.
//! The library is loaded from the folder `toy/tools/get-stt` fills, so the
//! program builds and runs without it.

use std::ffi::{CStr, CString};
use std::path::{Path, PathBuf};
use std::sync::Arc;

use anyhow::{Context, Result, bail};

#[allow(
    non_camel_case_types,
    non_snake_case,
    non_upper_case_globals,
    dead_code
)]
#[allow(
    clippy::all,
    clippy::undocumented_unsafe_blocks,
    unsafe_op_in_unsafe_fn,
    unnecessary_transmutes
)]
mod ffi {
    include!(concat!(env!("OUT_DIR"), "/sherpa.rs"));
}

const LIBRARY: &str = if cfg!(target_os = "macos") {
    "libsherpa-onnx-c-api.dylib"
} else if cfg!(windows) {
    "sherpa-onnx-c-api.dll"
} else {
    "libsherpa-onnx-c-api.so"
};

/// # Safety
///
/// Runs the library's start code.
#[cfg(not(windows))]
unsafe fn load(path: &Path) -> Result<libloading::Library, libloading::Error> {
    // SAFETY: the caller vouches for the library.
    unsafe { libloading::Library::new(path) }
}

/// Windows has an old `onnxruntime.dll` of its own and would take that one:
/// the flag makes it look in the library's folder first.
///
/// # Safety
///
/// Runs the library's start code. `path` must be absolute.
#[cfg(windows)]
unsafe fn load(path: &Path) -> Result<libloading::Library, libloading::Error> {
    use libloading::os::windows::{LOAD_WITH_ALTERED_SEARCH_PATH, Library};
    // SAFETY: the caller vouches for the library and the path.
    unsafe { Library::load_with_flags(path, LOAD_WITH_ALTERED_SEARCH_PATH) }.map(Into::into)
}

/// The loaded library, shared by recognition and voices.
#[derive(Clone)]
pub struct Library(Arc<ffi::Sherpa>);

impl Library {
    /// # Errors
    ///
    /// When it is missing or another version.
    pub fn open(folder: &Path) -> Result<Self> {
        let path = std::path::absolute(folder.join(LIBRARY))?;
        // SAFETY: this runs the library's start code. It is the one the
        // project's own script downloaded, and the bindings come from the
        // header of the same version.
        let api = unsafe { load(&path).and_then(|l| ffi::Sherpa::from_library(l)) }
            .with_context(|| format!("cannot load {} (run toy/tools/get-stt)", path.display()))?;
        Ok(Self(Arc::new(api)))
    }
}

fn threads() -> i32 {
    std::thread::available_parallelism().map_or(1, |n| (n.get() / 2).clamp(1, 4) as i32)
}

/// The model's file, the small int8 one if there are two.
fn part(dir: &Path, name: &str) -> Result<CString> {
    let found = [format!("{name}.int8.onnx"), format!("{name}.onnx")]
        .into_iter()
        .map(|n| dir.join(n))
        .find(|p| p.exists());
    c_path(&found.with_context(|| format!("no {name} in {}", dir.display()))?)
}

fn c_path(path: &Path) -> Result<CString> {
    if !path.exists() {
        bail!("{} is missing", path.display());
    }
    Ok(CString::new(
        path.to_str().context("the path is not UTF-8")?,
    )?)
}

/// Speech to text.
pub struct Recognizer {
    lib: Library,
    handle: *const ffi::SherpaOnnxOfflineRecognizer,
}

// SAFETY: the handle is owned by this value alone and sherpa-onnx ties it to
// no thread. It is not `Sync`; callers share it behind a mutex.
unsafe impl Send for Recognizer {}

impl Recognizer {
    /// Loads the model; this takes a few seconds.
    ///
    /// # Errors
    ///
    /// When files are missing or the model does not load.
    pub fn open(lib: &Library, model: &Path) -> Result<Self> {
        let encoder = part(model, "encoder")?;
        let decoder = part(model, "decoder")?;
        let joiner = part(model, "joiner")?;
        let tokens = c_path(&model.join("tokens.txt"))?;
        let mut cfg = ffi::SherpaOnnxOfflineRecognizerConfig::default();
        cfg.feat_config.sample_rate = 16_000;
        cfg.feat_config.feature_dim = 80;
        cfg.model_config.transducer.encoder = encoder.as_ptr();
        cfg.model_config.transducer.decoder = decoder.as_ptr();
        cfg.model_config.transducer.joiner = joiner.as_ptr();
        cfg.model_config.tokens = tokens.as_ptr();
        cfg.model_config.num_threads = threads();
        cfg.model_config.provider = c"cpu".as_ptr();
        cfg.model_config.model_type = c"nemo_transducer".as_ptr();
        cfg.decoding_method = c"greedy_search".as_ptr();
        // SAFETY: every pointer in `cfg` is null or a live C string, and the
        // library copies the texts before it returns.
        let handle = unsafe { lib.0.SherpaOnnxCreateOfflineRecognizer(&raw const cfg) };
        if handle.is_null() {
            bail!(
                "sherpa-onnx could not load the model in {}",
                model.display()
            );
        }
        Ok(Self {
            lib: lib.clone(),
            handle,
        })
    }

    /// The words in the sound; empty for near silence, where the model would invent some.
    #[must_use]
    pub fn transcribe(&self, pcm: &[i16], rate: u32) -> String {
        if pcm.iter().all(|s| s.unsigned_abs() < 600) {
            return String::new();
        }
        let mut samples: Vec<f32> = pcm.iter().map(|s| f32::from(*s) / 32768.0).collect();
        samples.resize(samples.len() + rate as usize / 4, 0.0); // the last word needs some quiet after it
        let (Ok(count), Ok(rate)) = (i32::try_from(samples.len()), i32::try_from(rate)) else {
            return String::new();
        };
        let api = &self.lib.0;
        // SAFETY: `handle` is live as long as `self`. The stream and the
        // result are checked for null, used only here and destroyed once;
        // `samples` outlives the call that copies it.
        unsafe {
            let stream = api.SherpaOnnxCreateOfflineStream(self.handle);
            if stream.is_null() {
                return String::new();
            }
            api.SherpaOnnxAcceptWaveformOffline(stream, rate, samples.as_ptr(), count);
            api.SherpaOnnxDecodeOfflineStream(self.handle, stream);
            let result = api.SherpaOnnxGetOfflineStreamResult(stream);
            let mut words = String::new();
            if !result.is_null() {
                if !(*result).text.is_null() {
                    words = CStr::from_ptr((*result).text)
                        .to_string_lossy()
                        .trim()
                        .to_owned();
                }
                api.SherpaOnnxDestroyOfflineRecognizerResult(result);
            }
            api.SherpaOnnxDestroyOfflineStream(stream);
            words
        }
    }
}

impl Drop for Recognizer {
    fn drop(&mut self) {
        // SAFETY: made by the library and destroyed only here.
        unsafe { self.lib.0.SherpaOnnxDestroyOfflineRecognizer(self.handle) };
    }
}

/// The ten Supertonic voices, one model.
pub struct Supertonic {
    lib: Library,
    handle: *const ffi::SherpaOnnxOfflineTts,
}

// SAFETY: as for `Recognizer`.
unsafe impl Send for Supertonic {}

impl Supertonic {
    #[must_use]
    pub fn is_complete(dir: &Path) -> bool {
        ["tts.json", "voice.bin", "unicode_indexer.bin"]
            .iter()
            .all(|f| dir.join(f).exists())
    }

    /// # Errors
    ///
    /// When files are missing or the model does not load.
    pub fn open(lib: &Library, dir: &Path) -> Result<Self> {
        let duration = part(dir, "duration_predictor")?;
        let encoder = part(dir, "text_encoder")?;
        let estimator = part(dir, "vector_estimator")?;
        let vocoder = part(dir, "vocoder")?;
        let json = c_path(&dir.join("tts.json"))?;
        let indexer = c_path(&dir.join("unicode_indexer.bin"))?;
        let style = c_path(&dir.join("voice.bin"))?;
        let mut cfg = ffi::SherpaOnnxOfflineTtsConfig::default();
        cfg.model.num_threads = threads();
        cfg.model.provider = c"cpu".as_ptr();
        cfg.max_num_sentences = 1;
        cfg.model.supertonic.duration_predictor = duration.as_ptr();
        cfg.model.supertonic.text_encoder = encoder.as_ptr();
        cfg.model.supertonic.vector_estimator = estimator.as_ptr();
        cfg.model.supertonic.vocoder = vocoder.as_ptr();
        cfg.model.supertonic.tts_json = json.as_ptr();
        cfg.model.supertonic.unicode_indexer = indexer.as_ptr();
        cfg.model.supertonic.voice_style = style.as_ptr();
        // SAFETY: as in `Recognizer::open`.
        let handle = unsafe { lib.0.SherpaOnnxCreateOfflineTts(&raw const cfg) };
        if handle.is_null() {
            bail!("sherpa-onnx could not load the voices in {}", dir.display());
        }
        Ok(Self {
            lib: lib.clone(),
            handle,
        })
    }

    /// Speech as samples in [-1, 1] and their rate.
    ///
    /// # Errors
    ///
    /// When the voice cannot say this text.
    pub fn speak(&self, text: &str, speaker: i32, lang: &str) -> Result<(Vec<f32>, u32)> {
        let text = CString::new(text)?;
        let extra = CString::new(serde_json::json!({ "lang": lang }).to_string())?;
        let cfg = ffi::SherpaOnnxGenerationConfig {
            sid: speaker,
            speed: 1.15, // its own pace is slow for a lively toy
            silence_scale: 0.2,
            num_steps: 8,
            extra: extra.as_ptr(),
            ..Default::default()
        };
        // SAFETY: `handle` is live, the texts outlive the call, no callback is
        // given. The audio is checked for null, copied and destroyed once.
        unsafe {
            let audio = self.lib.0.SherpaOnnxOfflineTtsGenerateWithConfig(
                self.handle,
                text.as_ptr(),
                &raw const cfg,
                None,
                std::ptr::null_mut(),
            );
            if audio.is_null() {
                bail!("the voice could not say this");
            }
            let n = usize::try_from((*audio).n).unwrap_or(0);
            let samples = if n == 0 || (*audio).samples.is_null() {
                Vec::new()
            } else {
                std::slice::from_raw_parts((*audio).samples, n).to_vec()
            };
            let rate = u32::try_from((*audio).sample_rate).unwrap_or(0);
            self.lib.0.SherpaOnnxDestroyOfflineTtsGeneratedAudio(audio);
            if samples.is_empty() || rate == 0 {
                bail!("the voice made no sound");
            }
            Ok((samples, rate))
        }
    }
}

impl Drop for Supertonic {
    fn drop(&mut self) {
        // SAFETY: made by the library and destroyed only here.
        unsafe { self.lib.0.SherpaOnnxDestroyOfflineTts(self.handle) };
    }
}

/// Where the models are: `.toy-sim` in this folder or above it, shared with `toy-sim`.
#[must_use]
pub fn find_models(start: &Path) -> Option<PathBuf> {
    start
        .ancestors()
        .map(|d| d.join(".toy-sim"))
        .find(|d| d.join("stt").exists() || d.join("tts").exists())
}
