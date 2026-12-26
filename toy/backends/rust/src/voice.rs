//! The toy's voice: Supertonic from the downloaded models, the Mac's own
//! voices, or none (then the toy babbles).

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::{Arc, Mutex};

use anyhow::{Context, Result, bail};

use crate::host::{VoicePoll, lock};
use crate::sherpa::{Library, Supertonic};

/// Voices of macOS that are jokes, not speech.
const NOVELTY: [&str; 15] = [
    "Albert",
    "Bad News",
    "Bahh",
    "Bells",
    "Boing",
    "Bubbles",
    "Cellos",
    "Good News",
    "Jester",
    "Organ",
    "Superstar",
    "Trinoids",
    "Whisper",
    "Wobble",
    "Zarvox",
];

#[derive(Debug, Clone, PartialEq, Eq)]
enum Engine {
    Supertonic(i32),
    /// The name `say -v` takes.
    MacOs(String),
    Babble,
    /// Captions only.
    Silent,
}

/// A voice to choose.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Voice {
    /// The same ids as in `toy-sim`.
    pub id: String,
    pub name: String,
    pub ru: bool,
    pub en: bool,
    engine: Engine,
}

impl Voice {
    #[must_use]
    pub fn speaks(&self, lang: &str) -> bool {
        if lang == "en" { self.en } else { self.ru }
    }

    fn both(id: &str, name: &str, engine: Engine) -> Self {
        Self {
            id: id.into(),
            name: name.into(),
            ru: true,
            en: true,
            engine,
        }
    }
}

#[derive(Default)]
enum Made {
    #[default]
    Nothing,
    Busy,
    Failed,
    Ready(Vec<i16>),
}

/// The line being made. A newer line, or a stop, makes older work worthless.
#[derive(Default)]
struct Job {
    number: u64,
    made: Made,
}

#[derive(Default)]
struct Choice {
    ru: String,
    en: String,
    problem: Option<String>,
}

struct Model {
    library: PathBuf,
    dir: PathBuf,
    loaded: Mutex<Option<Supertonic>>,
}

/// Makes speech, one line at a time, off the toy's threads.
pub struct Speech {
    voices: Vec<Voice>,
    supertonic: Option<Arc<Model>>,
    job: Arc<Mutex<Job>>,
    choice: Arc<Mutex<Choice>>,
}

impl Speech {
    /// `models`: the `.toy-sim` folder, if there is one.
    #[must_use]
    pub fn new(models: Option<&Path>) -> Self {
        let mut voices = Vec::new();
        let mut supertonic = None;
        if let Some(models) = models {
            let dir = models.join("tts/supertonic-3");
            if Supertonic::is_complete(&dir) {
                for n in 0..10 {
                    let style = format!("{}{}", if n < 5 { 'F' } else { 'M' }, n % 5 + 1);
                    let (id, name) = (format!("supertonic-{style}"), format!("Supertonic {style}"));
                    voices.push(Voice::both(&id, &name, Engine::Supertonic(n)));
                }
                supertonic = Some(Arc::new(Model {
                    library: models.join("stt/lib"),
                    dir,
                    loaded: Mutex::new(None),
                }));
            }
        }
        if cfg!(target_os = "macos")
            && let Ok(out) = Command::new("/usr/bin/say").args(["-v", "?"]).output()
        {
            voices.extend(mac_voices(&String::from_utf8_lossy(&out.stdout)));
        }
        voices.push(Voice::both("babble", "Babble", Engine::Babble));
        voices.push(Voice::both("none", "Captions only", Engine::Silent));
        Self {
            voices,
            supertonic,
            job: Arc::default(),
            choice: Arc::default(),
        }
    }

    pub fn voices(&self, lang: &str) -> impl Iterator<Item = &Voice> {
        self.voices.iter().filter(move |v| v.speaks(lang))
    }

    /// Unknown ids are kept: the voice may come back once it is downloaded again.
    pub fn choose(&self, ru: &str, en: &str) {
        let mut c = lock(&self.choice);
        (c.ru, c.en, c.problem) = (ru.to_owned(), en.to_owned(), None);
    }

    /// The voice for this language: the chosen one, else the first there is.
    #[must_use]
    pub fn current(&self, lang: &str) -> &Voice {
        let id = {
            let c = lock(&self.choice);
            if lang == "en" {
                c.en.clone()
            } else {
                c.ru.clone()
            }
        };
        self.voices(lang)
            .find(|v| v.id == id)
            .or_else(|| self.voices(lang).next())
            .expect("babble speaks every language")
    }

    #[must_use]
    pub fn problem(&self) -> Option<String> {
        lock(&self.choice).problem.clone()
    }

    /// Loads the neural voices now, so the first line does not wait for them.
    pub fn warm_up(&self, lang: &str) {
        if let (Some(model), Engine::Supertonic(_)) = (&self.supertonic, &self.current(lang).engine)
        {
            let model = Arc::clone(model);
            std::thread::spawn(move || drop(neural(&model, "а", 0, "ru")));
        }
    }

    pub fn start(&self, text: &str, lang: &str, rate: u32) {
        let voice = self.current(lang).clone();
        let mut job = lock(&self.job);
        job.number += 1;
        job.made = match voice.engine {
            Engine::Babble => Made::Failed,
            Engine::Silent => Made::Ready(Vec::new()),
            _ => Made::Busy,
        };
        if !matches!(job.made, Made::Busy) {
            return;
        }
        let number = job.number;
        drop(job);
        let (jobs, choice, model) = (
            Arc::clone(&self.job),
            Arc::clone(&self.choice),
            self.supertonic.clone(),
        );
        let (text, lang) = (text.to_owned(), lang.to_owned());
        std::thread::spawn(move || {
            let made = make(&voice.engine, model.as_deref(), &text, &lang, rate, || {
                lock(&jobs).number != number
            });
            let problem = made
                .as_ref()
                .err()
                .map(|e| format!("{}: {e:#}", voice.name));
            let mut job = lock(&jobs);
            if job.number == number {
                job.made = made.map_or(Made::Failed, Made::Ready);
                lock(&choice).problem = problem;
            }
        });
    }

    #[must_use]
    pub fn poll(&self) -> VoicePoll {
        match &lock(&self.job).made {
            Made::Busy => VoicePoll::Busy,
            Made::Ready(pcm) => VoicePoll::Ready(pcm.len()),
            Made::Failed | Made::Nothing => VoicePoll::Babble,
        }
    }

    #[must_use]
    pub fn take(&self) -> Vec<i16> {
        match std::mem::take(&mut lock(&self.job).made) {
            Made::Ready(pcm) => pcm,
            _ => Vec::new(),
        }
    }

    pub fn cancel(&self) {
        let mut job = lock(&self.job);
        job.number += 1;
        job.made = Made::Nothing;
    }
}

fn neural(model: &Model, text: &str, speaker: i32, lang: &str) -> Result<(Vec<f32>, u32)> {
    let mut loaded = lock(&model.loaded);
    if loaded.is_none() {
        *loaded = Some(Supertonic::open(
            &Library::open(&model.library)?,
            &model.dir,
        )?);
    }
    loaded
        .as_ref()
        .context("the voice is not loaded")?
        .speak(text, speaker, lang)
}

fn make(
    engine: &Engine,
    model: Option<&Model>,
    text: &str,
    lang: &str,
    rate: u32,
    stale: impl Fn() -> bool,
) -> Result<Vec<i16>> {
    let mut pcm = match engine {
        Engine::Supertonic(speaker) => {
            let model = model.context("the voice is not downloaded")?;
            drop(lock(&model.loaded)); // wait for the line before, which may take a while
            if stale() {
                return Ok(Vec::new());
            }
            let (samples, from) = neural(model, text, *speaker, lang)?;
            to_pcm16(&samples, from, rate)
        }
        Engine::MacOs(name) => mac_say(name, text, rate)?,
        Engine::Babble | Engine::Silent => Vec::new(),
    };
    trim_silence(&mut pcm, rate);
    Ok(pcm)
}

fn mac_say(voice: &str, text: &str, rate: u32) -> Result<Vec<i16>> {
    let dir = tempfile::tempdir()?;
    let (words, wav) = (dir.path().join("say.txt"), dir.path().join("say.wav"));
    std::fs::write(&words, text)?;
    let status = Command::new("/usr/bin/say")
        .args(["-v", voice, "--file-format=WAVE"])
        .arg(format!("--data-format=LEI16@{rate}"))
        .arg("-f")
        .arg(&words)
        .arg("-o")
        .arg(&wav)
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()?;
    if !status.success() {
        bail!("macOS speech failed");
    }
    let (pcm, got) = read_wav(&std::fs::read(&wav)?)?;
    if got != rate {
        bail!("macOS speech came at {got} samples a second");
    }
    Ok(pcm)
}

/// Mono 16-bit sound of a WAV file, and its rate.
///
/// # Errors
///
/// When it is another kind of file.
pub fn read_wav(bytes: &[u8]) -> Result<(Vec<i16>, u32)> {
    if bytes.len() < 12 || &bytes[..4] != b"RIFF" || &bytes[8..12] != b"WAVE" {
        bail!("not a WAV file");
    }
    let u16_at = |b: &[u8], i: usize| b.get(i..i + 2).map(|b| u16::from_le_bytes([b[0], b[1]]));
    let u32_at = |b: &[u8], i: usize| {
        b.get(i..i + 4)
            .map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
    };
    let (mut rate, mut at) = (0, 12);
    while let Some(size) = u32_at(bytes, at + 4) {
        let end = (at + 8).saturating_add(size as usize).min(bytes.len());
        let body = &bytes[at + 8..end];
        match &bytes[at..at + 4] {
            b"fmt " => {
                if (u16_at(body, 2), u16_at(body, 14)) != (Some(1), Some(16)) {
                    bail!("the WAV file is not mono 16-bit");
                }
                rate = u32_at(body, 4).unwrap_or(0);
            }
            b"data" if rate > 0 => {
                return Ok((
                    body.as_chunks::<2>()
                        .0
                        .iter()
                        .map(|b| i16::from_le_bytes([b[0], b[1]]))
                        .collect(),
                    rate,
                ));
            }
            _ => {}
        }
        at = end + (size as usize & 1);
    }
    bail!("the WAV file has no sound")
}

/// The Russian and English lines of `say -v ?`: `Eddy (English (UK)) en_GB  # Hello!`.
fn mac_voices(list: &str) -> Vec<Voice> {
    let mut out: Vec<Voice> = Vec::new();
    for line in list.lines() {
        let line = line.split('#').next().unwrap_or("").trim_end();
        let Some((full, locale)) = line.rsplit_once(char::is_whitespace) else {
            continue;
        };
        let full = full.trim();
        let (ru, en) = (locale.starts_with("ru"), locale.starts_with("en"));
        let short = full.split(" (").next().unwrap_or(full);
        if !(ru || en) || NOVELTY.contains(&short) {
            continue;
        }
        let plain: String = short
            .chars()
            .map(|c| {
                if c.is_ascii_alphanumeric() {
                    c.to_ascii_lowercase()
                } else {
                    '-'
                }
            })
            .collect();
        let region = locale.get(3..).unwrap_or("");
        let (id, name) = if matches!(region, "" | "US" | "RU") {
            (format!("macos-{plain}"), format!("{short} (macOS)"))
        } else {
            (
                format!("macos-{plain}-{}", region.to_lowercase()),
                format!("{short} {region} (macOS)"),
            )
        };
        if out.iter().all(|v| v.id != id) {
            out.push(Voice {
                id,
                name,
                ru,
                en,
                engine: Engine::MacOs(full.to_owned()),
            });
        }
    }
    // The clearest ones first: the first is the default.
    out.sort_by_key(|v| match v.id.as_str() {
        "macos-milena" | "macos-samantha" => 0,
        id if id.matches('-').count() == 1 => 1,
        _ => 2,
    });
    out
}

/// Another rate (windowed sinc), then 16 bits, every voice about equally loud.
fn to_pcm16(samples: &[f32], from: u32, to: u32) -> Vec<i16> {
    use std::f64::consts::PI;
    let ratio = f64::from(to) / f64::from(from);
    let resampled: Vec<f32> = if from == to {
        samples.to_vec()
    } else {
        let cutoff = 0.45 * ratio.min(1.0); // cycles per input sample
        let half = (12.0 / ratio.min(1.0)).ceil();
        let count = (samples.len() as f64 * ratio).round() as usize;
        (0..count)
            .map(|i| {
                let t = i as f64 / ratio;
                let first = (t.floor() - half + 1.0).max(0.0) as usize;
                let last = ((t.floor() + half) as usize).min(samples.len().saturating_sub(1));
                let (mut sum, mut weights) = (0.0, 0.0);
                for (k, s) in samples.iter().enumerate().take(last + 1).skip(first) {
                    let d = t - k as f64;
                    let sinc = if d.abs() < 1e-9 {
                        2.0 * cutoff
                    } else {
                        (2.0 * PI * cutoff * d).sin() / (PI * d)
                    };
                    let w = sinc * (0.5 + 0.5 * (PI * d / half).cos());
                    sum += f64::from(*s) * w;
                    weights += w;
                }
                if weights == 0.0 {
                    0.0
                } else {
                    (sum / weights) as f32
                }
            })
            .collect()
    };
    let peak = resampled.iter().fold(0.0f32, |p, s| p.max(s.abs()));
    let gain = if peak > 1e-4 { 0.9 / peak } else { 1.0 };
    resampled
        .iter()
        .map(|s| (s * gain * 32767.0).round() as i16)
        .collect()
}

/// Cuts the quiet around the speech to 60 ms, so the toy answers sooner.
fn trim_silence(pcm: &mut Vec<i16>, rate: u32) {
    let loud = |s: &i16| s.unsigned_abs() > 600;
    let keep = rate as usize * 60 / 1000;
    let (Some(first), Some(last)) = (pcm.iter().position(loud), pcm.iter().rposition(loud)) else {
        return;
    };
    pcm.truncate(last + keep);
    pcm.drain(..first.saturating_sub(keep));
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mac_voices_have_the_ids_of_toy_sim() {
        let list = "Milena              ru_RU    # Здравствуйте!\nZarvox              en_US    # Hello!\n\
                    Eddy (English (UK)) en_GB    # Hello!\nEddy (English (US)) en_US    # Hello!\nAnna de_DE # Hallo!\n";
        let ids: Vec<_> = mac_voices(list)
            .into_iter()
            .map(|v| (v.id, v.engine))
            .collect();
        assert_eq!(
            ids,
            [
                ("macos-milena".to_owned(), Engine::MacOs("Milena".into())),
                (
                    "macos-eddy".to_owned(),
                    Engine::MacOs("Eddy (English (US))".into())
                ),
                (
                    "macos-eddy-gb".to_owned(),
                    Engine::MacOs("Eddy (English (UK))".into())
                ),
            ]
        );
    }

    #[test]
    fn resampling_keeps_length_and_pitch() {
        let tone: Vec<f32> = (0..44_100)
            .map(|i| (i as f32 * 440.0 * std::f32::consts::TAU / 44_100.0).sin())
            .collect();
        let out = to_pcm16(&tone, 44_100, 16_000);
        assert_eq!(out.len(), 16_000);
        let rising = out.windows(2).filter(|w| w[0] < 0 && w[1] >= 0).count();
        assert!((438..=441).contains(&rising), "{rising}");
    }

    #[test]
    fn silence_is_trimmed_around_speech_only() {
        let mut pcm = vec![0i16; 16_000];
        pcm[8000..9000].fill(5000);
        trim_silence(&mut pcm, 16_000);
        assert_eq!(pcm.len(), 1000 + 2 * 960 - 1);
        let mut quiet = vec![0i16; 100];
        trim_silence(&mut quiet, 16_000);
        assert_eq!(quiet.len(), 100);
    }

    #[test]
    fn damaged_wav_files_are_errors() {
        assert!(read_wav(b"RIFF").is_err());
        assert!(read_wav(b"RIFF\0\0\0\0WAVEfmt \xff\xff\xff\xff").is_err());
    }

    #[test]
    fn a_stop_drops_the_line_and_without_a_voice_the_toy_babbles() {
        let s = Speech::new(None);
        s.choose("none", "babble");
        s.start("Привет", "ru", 16_000);
        assert_eq!(s.poll(), VoicePoll::Ready(0));
        s.cancel();
        assert_eq!(s.poll(), VoicePoll::Babble);
        s.start("Hello", "en", 16_000);
        assert_eq!(s.poll(), VoicePoll::Babble);
    }
}
