//! One toy at work: ticks it, moves its sound, keeps what it remembers and
//! tells the window what changed. The window (or a test) sends [`Command`]s
//! and reads the [`View`].

use std::collections::VecDeque;
use std::path::PathBuf;
use std::sync::mpsc::{Receiver, Sender, channel};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};

use anyhow::Result;
use base64::Engine as _;
use base64::engine::general_purpose::STANDARD as BASE64;
use serde_json::{Value, json};
use time::OffsetDateTime;
use time::format_description::well_known::Rfc3339;

use crate::audio::{Mic, Speaker};
use crate::fur;
use crate::host::{HttpReply, HttpRequest, Services, VoicePoll, lock};
use crate::models::{Choice, Source, Tested};
use crate::net::Net;
use crate::settings::{SCREENS, Settings};
use crate::sherpa::{Library, Recognizer};
use crate::store::Store;
use crate::toy::{Event, Input, Note, Picture, Pose, Start, Status, Toy};
use crate::voice::Speech;

const TICK: Duration = Duration::from_millis(10);
const PICTURE_EVERY: Duration = Duration::from_millis(33);
const STATUS_EVERY: Duration = Duration::from_millis(100);
const DETAILS_EVERY: Duration = Duration::from_millis(1000);
const CHECK_EVERY: Duration = Duration::from_secs(300);
const CHECK_OFFLINE_EVERY: Duration = Duration::from_secs(60);
/// How much sound waits at the speaker: enough for a late tick.
const AHEAD: usize = 3200;
/// Heard after the button is released, so the last word is not cut.
const TAIL: Duration = Duration::from_millis(350);
/// The microphone closes when nobody has talked for this long.
const MIC_IDLE: Duration = Duration::from_secs(20);
const LINES_MAX: usize = 400;
const SAVE_AFTER: Duration = Duration::from_millis(500);
/// `kMaxStateBytes`.
const TOY_FILE_MAX: u64 = 900 * 1024;

/// A grown-up's mark or comment.
#[derive(Debug, Clone, Default)]
pub struct Mark {
    /// The line it is about, or none.
    pub line: Option<Line>,
    pub topic: String,
    pub note: String,
    pub better: String,
}

/// Reasons the toy itself learns from (ADR 0003); they go with one of its lines.
pub const REASONS: [(&str, &str); 8] = [
    ("too_hard", "Too hard"),
    ("too_easy", "Too easy"),
    ("scary", "Scary"),
    ("rude", "Rude"),
    ("not_funny", "Not funny"),
    ("wrong_for_age", "Wrong for the age"),
    ("wrong_fact", "Wrong fact"),
    ("other", "Other"),
];
/// Subjects of a comment, only for people.
pub const TOPICS: [(&str, &str); 5] = [
    ("speech", "Misheard or voice"),
    ("behaviour", "What the toy did"),
    ("bug", "Something broke"),
    ("ui", "This window"),
    ("idea", "An idea"),
];

#[derive(Debug, Clone)]
pub enum Command {
    /// Squeeze the paw and talk; let go with [`Command::Release`].
    Squeeze,
    Release,
    Stop,
    Mute(bool),
    Say(String),
    Restart,
    Tap,
    /// As if the child shook the toy.
    Shake,
    /// Holds the paw without a word: the status page.
    LongPress,
    TryVoice,
    /// The panel with what the toy knows opened.
    Knowledge,
    /// Writes what the toy knows to a file.
    SaveToy(PathBuf),
    /// Shows what the toy would become, before it does.
    Offer(Offer),
    /// Does what was offered. True: all dates move, as if saved just now.
    Accept(bool),
    Decline,
    /// Switches a mark off or on, or removes it.
    Note {
        index: usize,
        line: String,
        remove: bool,
    },
    TouchEar(i32),
    Band(String),
    Lang(String),
    Settings(Settings),
    CheckModels,
    /// The panel with the models opened: ask how the usual ones are.
    CheckUsual,
    /// Asks a server for its models, without using it.
    TestModel {
        number: u32,
        choice: Choice,
        /// Use the saved key, if this is the server it was saved for.
        keep_key: bool,
    },
    /// From the next turn on.
    UseModel {
        choice: Choice,
        keep_key: bool,
    },
    Mark(Mark),
    RunModels,
    RunStart(Value),
    RunStop,
    RunForget(String),
    /// The window can draw with the graphics chip.
    Graphics,
    /// The window closes: save and end.
    Quit,
}

/// Another memory for the toy.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Offer {
    Load(PathBuf),
    /// The one before the last file or fresh start.
    Undo,
    Forget,
}

/// An [`Offer`] looked at.
#[derive(Debug, Clone)]
pub struct Offered {
    pub what: Offer,
    /// Who is in it (`describeState`); null for a fresh start.
    pub about: Value,
    /// Who the toy knows now; null: nobody.
    pub now: Value,
    text: String,
}

/// What the toy knows, for its panel.
#[derive(Debug, Clone, Default)]
pub struct Knowledge {
    /// `StateDesk::stats`.
    pub stats: Value,
    /// The toy that can come back, or null.
    pub earlier: Value,
    pub notes: Vec<Note>,
    pub offered: Option<Offered>,
}

/// Which language models the toy asks, for their panel.
#[derive(Debug, Clone, Default)]
pub struct Models {
    /// Without the key.
    pub choice: Choice,
    pub has_key: bool,
    /// `toy_usual_health`.
    pub usual: Value,
    /// The number of the test that still runs; 0: none.
    pub testing: u32,
    pub tested: Option<(u32, Tested)>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Who {
    #[default]
    Toy,
    Child,
    Brain,
}

/// A line of the conversation.
#[derive(Debug, Clone, Default)]
pub struct Line {
    pub n: u64,
    /// The toy's own number for its line; 0 for the others.
    pub id: u32,
    pub who: Who,
    pub text: String,
    pub source: String,
    pub band: String,
    pub at: String,
}

/// Written conversations played to models (ADR 0014).
#[derive(Debug, Clone, Default)]
pub struct Runs {
    pub models: Vec<Value>,
    pub problems: Vec<String>,
    pub asking: bool,
    pub running: bool,
    pub progress: String,
    /// The saved records, newest first.
    pub records: Arc<Vec<Value>>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum MicState {
    #[default]
    Ready,
    Missing,
    /// No model to understand speech with.
    NoRecognizer,
    Open,
    Problem,
}

/// What the window shows. Cheap to clone.
#[derive(Debug, Clone, Default)]
pub struct View {
    pub picture: Arc<Picture>,
    /// Instead of the picture: what the graphics chip draws, and its mesh.
    pub fur: Option<Arc<fur::Frame>>,
    pub fur_mesh: Option<Arc<fur::Mesh>>,
    /// Grows with every new picture.
    pub pictures: u64,
    pub status: Status,
    pub details: Arc<Value>,
    pub health: Arc<Value>,
    pub lines: Arc<Vec<Line>>,
    pub caption: String,
    pub mic: MicState,
    pub mic_problem: String,
    /// 0..1, how loud it is while the toy listens.
    pub level: f32,
    pub voice: String,
    pub voice_problem: String,
    pub storage_problem: String,
    /// A short message, and when it came.
    pub toast: Option<(String, Instant)>,
    pub runs: Runs,
    pub knowledge: Arc<Knowledge>,
    /// The person switched the language model off.
    pub llm_off: bool,
    /// None: the models cannot be changed in the window.
    pub models: Option<Arc<Models>>,
    /// Why the toy cannot go on.
    pub fatal: Option<String>,
}

/// Whether the window may change the language models.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Switch {
    Off,
    /// The command line named the models for this run; the saved server only
    /// fills in the boxes.
    ThisRun,
    /// Starts with the saved choice.
    Saved,
}

/// How a session starts.
#[derive(Debug, Clone)]
pub struct Options {
    pub data: PathBuf,
    /// The `.toy-sim` folder with recognition and voices.
    pub models: Option<PathBuf>,
    pub switch: Switch,
    /// A fixed model for the servers on this computer; empty: the toy picks.
    pub local_model: String,
    /// Neither speaker nor microphone.
    pub silent: bool,
    pub seed: Option<u32>,
}

/// What the toy asks for, answered by the parts of this program.
struct Parts {
    net: Net,
    speech: Speech,
    models: Option<PathBuf>,
    recognizer: OnceLock<Result<Mutex<Recognizer>, String>>,
}

impl Parts {
    /// Loads the model the first time; others wait.
    fn recognizer(&self) -> Result<&Mutex<Recognizer>, &str> {
        self.recognizer
            .get_or_init(|| {
                let dir = self
                    .models
                    .as_ref()
                    .ok_or("speech recognition is not downloaded")?
                    .join("stt");
                let open =
                    || Recognizer::open(&Library::open(&dir.join("lib"))?, &dir.join("model"));
                open().map(Mutex::new).map_err(|e| format!("{e:#}"))
            })
            .as_ref()
            .map_err(String::as_str)
    }
}

impl Services for Parts {
    fn http(&self, request: HttpRequest) -> HttpReply {
        self.net.send(&request)
    }
    fn transcribe(&self, pcm: &[i16], rate: u32, _lang: &str) -> String {
        self.recognizer()
            .map(|r| lock(r).transcribe(pcm, rate))
            .unwrap_or_default()
    }
    fn voice_start(&self, text: &str, lang: &str, rate: u32) {
        self.speech.start(text, lang, rate);
    }
    fn voice_poll(&self) -> VoicePoll {
        self.speech.poll()
    }
    fn voice_take(&self) -> Vec<i16> {
        self.speech.take()
    }
    fn voice_cancel(&self) {
        self.speech.cancel();
    }
}

/// Names of voices for the settings: id and label.
pub type VoiceNames = Vec<(String, String)>;

/// The window's end of a session.
#[derive(Clone)]
pub struct Remote {
    pub commands: Sender<Command>,
    pub view: Arc<Mutex<View>>,
    pub voices_ru: Arc<VoiceNames>,
    pub voices_en: Arc<VoiceNames>,
    /// What the session started with.
    pub settings: Settings,
}

impl Remote {
    pub fn send(&self, command: Command) {
        // Fails only after the toy stopped, and then the window says why.
        let _ = self.commands.send(command);
    }
}

pub struct Session {
    toy: Toy,
    parts: Arc<Parts>,
    store: Store,
    settings: Settings,
    switch: Switch,
    choice: Choice,
    commands: Receiver<Command>,
    view: Arc<Mutex<View>>,
    speaker: Speaker,
    mic: Option<Mic>,
    mic_ok: bool,
    release_at: Option<Instant>,
    talked_at: Instant,
    stops: u32,
    started: Instant,
    look_since: Instant,
    /// When the next picture is due.
    picture_due: Instant,
    stated: Instant,
    detailed: Instant,
    checked: Instant,
    line_count: u64,
    recent: VecDeque<Value>,
    /// When the settings last changed, until they are saved.
    unsaved: Option<Instant>,
    quit: bool,
    graphics: bool,
    /// Bones of the mesh the window has.
    fur_bones: Option<usize>,
    face_shown: bool,
}

fn now() -> String {
    OffsetDateTime::now_utc()
        .format(&Rfc3339)
        .unwrap_or_default()
}

/// Tells the toy which models to ask. Returns whether there is one.
fn take_model(toy: &mut Toy, net: &Net, choice: &mut Choice) -> Result<bool> {
    // One that is no longer set up means the usual order.
    if !net.providers().split(',').any(|p| p == choice.first) {
        choice.first.clear();
    }
    let own = if choice.is_own() {
        net.add_own(choice.clone())
    } else {
        String::new()
    };
    toy.choose_model(&choice.first, &own, &choice.model)
}

impl Session {
    /// Starts the toy with what it remembers.
    ///
    /// # Errors
    ///
    /// When the WebAssembly does not run or its memories cannot be read.
    pub fn start(options: Options, net: Net) -> Result<(Self, Remote)> {
        let store = Store::open(&options.data)?;
        let settings = Settings::parse(store.settings().as_deref());
        let speech = Speech::new(options.models.as_deref());
        speech.choose(&settings.voice_ru, &settings.voice_en);
        speech.warm_up(&settings.lang);
        let names = |lang| {
            Arc::new(
                speech
                    .voices(lang)
                    .map(|v| (v.id.clone(), v.name.clone()))
                    .collect::<VoiceNames>(),
            )
        };
        let (voices_ru, voices_en) = (names("ru"), names("en"));

        let has_stt = options
            .models
            .as_ref()
            .is_some_and(|m| m.join("stt/model").exists());
        let has_mic = !options.silent && Mic::is_there();
        let parts = Arc::new(Parts {
            net,
            speech,
            models: options.models,
            recognizer: OnceLock::new(),
        });
        if has_stt && has_mic {
            // The first answer should not wait for the model.
            let parts = Arc::clone(&parts);
            std::thread::spawn(move || {
                drop(
                    parts
                        .recognizer()
                        .map(|r| lock(r).transcribe(&[1000; 1600], 16_000)),
                )
            });
        }

        let mut toy = Toy::new(Arc::clone(&parts) as Arc<dyn Services>)?;
        for (key, value) in store.all()? {
            toy.preload(&key, &value)?;
        }
        let providers = parts.net.providers();
        // Only for variety in the toy's words, so the clock is random enough.
        let seed = options
            .seed
            .unwrap_or_else(|| OffsetDateTime::now_utc().nanosecond());
        let start = Start {
            lang: &settings.lang,
            size: SCREENS[0].width,
            round: SCREENS[0].round,
            providers: &providers,
            local_model: &options.local_model,
            seed,
        };
        let mut llm = toy.start(&start)?;
        let mut choice = match options.switch {
            Switch::Off => Choice::default(),
            _ => Choice::parse(store.models().as_deref()),
        };
        if options.switch == Switch::ThisRun {
            choice.source = Source::Online;
            choice.first.clear();
        }
        if choice.is_own() || !choice.first.is_empty() {
            llm = take_model(&mut toy, &parts.net, &mut choice)?;
        }
        toy.use_mic(has_stt && has_mic)?;
        toy.set_pitch(settings.pitch)?;
        if settings.muted {
            toy.press(Input::MuteOn)?;
        }
        let screen = settings.screen();
        toy.set_screen(screen.width, screen.height, screen.round)?;
        toy.set_face(&settings.face)?;
        toy.set_lively(settings.lively)?;
        toy.llm_check()?;

        let (speaker, speaker_problem) = Speaker::open(options.silent);
        let (sender, commands) = channel();
        let view = Arc::new(Mutex::new(View {
            mic: if !has_stt {
                MicState::NoRecognizer
            } else if has_mic {
                MicState::Ready
            } else {
                MicState::Missing
            },
            voice_problem: speaker_problem.unwrap_or_default(),
            runs: Runs {
                records: Arc::new(store.runs(200)?),
                ..Runs::default()
            },
            ..View::default()
        }));
        let at = Instant::now();
        let mut session = Self {
            toy,
            parts,
            store,
            settings,
            switch: options.switch,
            choice,
            commands,
            view: Arc::clone(&view),
            speaker,
            mic: None,
            mic_ok: has_stt && has_mic,
            release_at: None,
            talked_at: at,
            stops: 0,
            started: at,
            look_since: at,
            picture_due: at,
            stated: at,
            detailed: at,
            checked: at,
            line_count: 0,
            recent: VecDeque::new(),
            unsaved: None,
            quit: false,
            graphics: false,
            fur_bones: None,
            face_shown: true,
        };
        session.note(&if session.choice.is_own() {
            "(LLM on: your own server)".into()
        } else if llm {
            format!("(LLM on: {})", providers.replace(',', ", "))
        } else {
            "(offline: the script's own rules)".into()
        });
        for problem in session.parts.net.secrets().problems.clone() {
            session.note(&problem);
        }
        session.show_state()?;
        let settings = session.settings.clone();
        Ok((
            session,
            Remote {
                commands: sender,
                view,
                voices_ru,
                voices_en,
                settings,
            },
        ))
    }

    /// Runs until the window is gone or the toy breaks. `changed` is called
    /// when there is something new to show.
    pub fn run(mut self, changed: impl Fn()) {
        loop {
            let began = Instant::now();
            match self.step() {
                Ok(true) => changed(),
                Ok(false) => {}
                Err(e) => {
                    lock(&self.view).fatal = Some(format!("{e:#}"));
                    changed();
                    return;
                }
            }
            if self.quit {
                self.save_settings();
                return;
            }
            std::thread::sleep(TICK.saturating_sub(began.elapsed()));
        }
    }

    /// One tick. True: the view changed.
    ///
    /// # Errors
    ///
    /// When the toy crashed.
    pub fn step(&mut self) -> Result<bool> {
        if let Some(why) = self.toy.take_failure() {
            anyhow::bail!(why);
        }
        while let Ok(command) = self.commands.try_recv() {
            self.obey(command)?;
        }
        // Turning the toy sends many changes; one save after the last is enough.
        if self.unsaved.is_some_and(|t| t.elapsed() >= SAVE_AFTER) {
            self.save_settings();
        }
        self.listen()?;
        self.toy.tick()?;
        self.play()?;
        let mut changed = false;
        for event in self.toy.take_events()? {
            self.handle(event);
            changed = true;
        }
        let now = Instant::now();
        if now >= self.picture_due {
            self.picture_due = due_after(self.picture_due, now);
            changed |= self.draw()?;
            // With a picture: the window is drawn once for both.
            if self.stated.elapsed() >= STATUS_EVERY {
                self.show_state()?;
                changed = true;
            }
        }
        Ok(changed)
    }

    fn obey(&mut self, command: Command) -> Result<()> {
        match command {
            Command::Squeeze => {
                self.release_at = None;
                self.open_mic();
                self.toy.press(Input::SqueezeDown)?;
            }
            Command::Release => self.release_at = Some(Instant::now() + TAIL),
            Command::Stop => {
                self.release_at = None;
                self.toy.press(Input::Stop)?;
            }
            Command::Mute(on) => {
                self.toy
                    .press(if on { Input::MuteOn } else { Input::MuteOff })?;
                if on {
                    self.release_at = None;
                    self.mic = None;
                }
                self.settings.muted = on;
                self.unsaved = Some(Instant::now());
            }
            Command::Say(text) => self.toy.child_says(&text)?,
            Command::Restart => {
                let words = if self.lang() == "en" {
                    "start over"
                } else {
                    "давай заново"
                };
                self.toy.child_says(words)?;
            }
            Command::Tap => self.toy.press(Input::Tap)?,
            Command::Shake => self.toy.press(Input::Shake)?,
            Command::LongPress => self.toy.press(Input::LongPress)?,
            Command::TryVoice => {
                let words = if self.lang() == "en" {
                    "Hi! This is my new voice."
                } else {
                    "Привет! Теперь у меня такой голос."
                };
                if !self.toy.preview_voice(words)? {
                    self.toast("The toy is busy. Try again in a moment.".into());
                }
            }
            Command::Knowledge => self.read_knowledge(None)?,
            Command::SaveToy(path) => {
                let saved = self.ask_state(&json!({ "do": "save" }))?;
                let text = match saved {
                    Ok(answer) => {
                        let text = answer["text"].as_str().unwrap_or_default();
                        match std::fs::write(&path, text) {
                            Ok(()) => format!("Saved to {}.", path.display()),
                            Err(e) => format!("Not saved: {e}"),
                        }
                    }
                    Err(why) => why,
                };
                self.toast(text);
            }
            Command::Offer(what) => match self.look_at(what)? {
                Ok(offered) => self.read_knowledge(Some(offered))?,
                Err(why) => self.toast(why),
            },
            Command::Accept(as_if_now) => self.accept(as_if_now)?,
            Command::Decline => self.read_knowledge(None)?,
            Command::Note {
                index,
                line,
                remove,
            } => {
                if !self.toy.change_note(index, &line, remove)? {
                    self.toast("The list has changed. Try again.".into());
                }
                self.read_knowledge(None)?;
            }
            Command::TouchEar(side) => {
                let time = self.look_time();
                self.toy.touch_ear(side, time)?;
            }
            Command::Band(band) => self.toy.set_band(&band)?,
            Command::Lang(lang) => {
                if lang != self.lang() {
                    self.toy.child_says(if lang == "en" {
                        "speak English"
                    } else {
                        "говори по-русски"
                    })?;
                }
                self.settings.lang = lang;
                self.unsaved = Some(Instant::now());
            }
            Command::Settings(new) => {
                if (new.movement, new.preview) != (self.settings.movement, self.settings.preview) {
                    self.look_since = Instant::now();
                }
                if new.pitch != self.settings.pitch {
                    self.toy.set_pitch(new.pitch)?;
                }
                if (&new.voice_ru, &new.voice_en)
                    != (&self.settings.voice_ru, &self.settings.voice_en)
                {
                    self.parts.speech.choose(&new.voice_ru, &new.voice_en);
                }
                self.change_body(&new)?;
                // These two have commands of their own.
                let (lang, muted) = (self.settings.lang.clone(), self.settings.muted);
                self.settings = Settings { lang, muted, ..new };
                self.unsaved = Some(Instant::now());
            }
            Command::CheckModels => {
                self.checked = Instant::now();
                self.toy.llm_check()?;
            }
            Command::CheckUsual => self.toy.usual_check()?,
            Command::TestModel {
                number,
                choice,
                keep_key,
            } => {
                let choice = choice.with_saved_key(keep_key, &self.choice);
                self.change_models(|m| m.testing = number);
                let (parts, view) = (Arc::clone(&self.parts), Arc::clone(&self.view));
                std::thread::spawn(move || {
                    let tested = parts.net.test(&choice);
                    if let Some(m) = &mut lock(&view).models {
                        let m = Arc::make_mut(m);
                        // Another test may have begun meanwhile.
                        if m.testing == number {
                            m.testing = 0;
                            m.tested = Some((number, tested));
                        }
                    }
                });
            }
            Command::UseModel { choice, keep_key } => {
                if self.switch != Switch::Off {
                    let answer = self.use_model(choice.with_saved_key(keep_key, &self.choice))?;
                    self.toast(answer);
                }
            }
            Command::Mark(mark) => {
                let answer = self.mark(&mark)?;
                self.toast(answer);
            }
            Command::RunModels => {
                let why = self.toy.scenario_models()?;
                lock(&self.view).runs.asking = why.is_empty();
                self.toast_if(why);
            }
            Command::RunStart(plan) => {
                let why = self.toy.scenario_start(&plan)?;
                lock(&self.view).runs.running = why.is_empty();
                self.toast_if(why);
            }
            Command::RunStop => self.toy.scenario_stop()?,
            Command::Quit => self.quit = true,
            Command::Graphics => self.graphics = true,
            Command::RunForget(id) => {
                let result = self.store.forget_run(&id);
                self.kept(result);
                self.read_runs();
            }
        }
        Ok(())
    }

    fn change_models(&self, change: impl FnOnce(&mut Models)) {
        if let Some(m) = &mut lock(&self.view).models {
            change(Arc::make_mut(m));
        }
    }

    /// Asks these models from the next turn on and keeps the choice. Returns
    /// what to tell the person.
    fn use_model(&mut self, mut choice: Choice) -> Result<String> {
        take_model(&mut self.toy, &self.parts.net, &mut choice)?;
        self.toy.use_llm(self.settings.llm)?;
        self.checked = Instant::now();
        let mut answer = if choice.is_own() {
            "The toy now asks your own server.".to_owned()
        } else if choice.first.is_empty() {
            "The toy now asks the default models.".to_owned()
        } else {
            format!(
                "The toy now asks the default models, {} first.",
                choice.first
            )
        };
        if let Err(e) = self.store.save_models(&serde_json::to_string(&choice)?) {
            answer = format!("{answer} It could not be saved for next time: {e:#}");
        }
        self.choice = choice;
        self.show_models()?;
        // The light must not show the old ones for another second.
        let health = self.parts.net.readable(self.toy.llm_health()?);
        lock(&self.view).health = Arc::new(health);
        Ok(answer)
    }

    fn show_models(&mut self) -> Result<()> {
        if self.switch == Switch::Off {
            return Ok(());
        }
        let usual = self.parts.net.readable(self.toy.usual_health()?);
        let mut v = lock(&self.view);
        let m = Arc::make_mut(v.models.get_or_insert_default());
        m.usual = usual;
        m.has_key = !self.choice.key.is_empty();
        m.choice = Choice {
            key: String::new(),
            ..self.choice.clone()
        };
        Ok(())
    }

    /// Tells the toy which of its looks and which of its pretend hardware changed.
    fn change_body(&mut self, new: &Settings) -> Result<()> {
        let old = &self.settings;
        if new.face != old.face {
            self.toy.set_face(&new.face)?;
        }
        if new.screen != old.screen {
            let s = new.screen();
            self.toy.set_screen(s.width, s.height, s.round)?;
        }
        if new.lively != old.lively {
            self.toy.set_lively(new.lively)?;
        }
        if new.llm != old.llm {
            self.toy.use_llm(new.llm)?;
            lock(&self.view).llm_off = !new.llm;
        }
        let (now, was) = (new.body, old.body);
        if now.shutter != was.shutter {
            self.toy.press(if now.shutter {
                Input::ShutterClosed
            } else {
                Input::ShutterOpen
            })?;
        }
        if now != was {
            self.toy
                .set_power(now.battery, now.temperature, now.charging)?;
        }
        Ok(())
    }

    /// The toy's answer about its memory, or why not.
    fn ask_state(&mut self, request: &Value) -> Result<Result<Value, String>> {
        let answer = self.toy.state(request)?;
        Ok(if answer["ok"] == true {
            Ok(answer)
        } else {
            Err(answer["text"].as_str().unwrap_or_default().to_owned())
        })
    }

    /// Whose memory a file is, or null.
    fn describe_toy(&mut self, text: &str) -> Result<Result<Value, String>> {
        let answer = self.ask_state(&json!({ "do": "look", "text": text }))?;
        Ok(answer.map(|a| a["about"].clone()))
    }

    fn look_at(&mut self, what: Offer) -> Result<Result<Offered, String>> {
        let mut text = String::new();
        let about = match &what {
            Offer::Load(path) => {
                text = match read_toy(path) {
                    Ok(text) => text,
                    Err(why) => return Ok(Err(why)),
                };
                self.describe_toy(&text)?
            }
            Offer::Undo => self
                .ask_state(&json!({ "do": "undoable" }))?
                .map(|a| a["about"].clone())
                .and_then(|a| {
                    if a.is_null() {
                        Err("There is nothing to go back to.".into())
                    } else {
                        Ok(a)
                    }
                }),
            Offer::Forget => Ok(Value::Null),
        };
        let about = match about {
            Ok(about) => about,
            Err(why) => return Ok(Err(why)),
        };
        // A toy that knows nobody is no file.
        let now = match self.ask_state(&json!({ "do": "save" }))? {
            Ok(saved) => self
                .describe_toy(saved["text"].as_str().unwrap_or_default())?
                .unwrap_or_default(),
            Err(_) => Value::Null,
        };
        Ok(Ok(Offered {
            what,
            about,
            now,
            text,
        }))
    }

    fn accept(&mut self, as_if_now: bool) -> Result<()> {
        let Some(offered) = lock(&self.view).knowledge.offered.clone() else {
            return Ok(());
        };
        let (request, done) = match offered.what {
            Offer::Load(_) => (
                json!({ "do": "load", "text": offered.text, "asIfNow": as_if_now }),
                "Loaded. The toy starts talking with this memory.",
            ),
            Offer::Undo => (json!({ "do": "undo" }), "The earlier toy is back."),
            Offer::Forget => (json!({ "do": "forget" }), "The toy has started over."),
        };
        let result = self.ask_state(&request)?;
        self.toast(result.map_or_else(|why| why, |_| done.into()));
        self.read_knowledge(None)
    }

    fn read_knowledge(&mut self, offered: Option<Offered>) -> Result<()> {
        let mut about = |what: &str| -> Result<Value> {
            Ok(self.toy.state(&json!({ "do": what }))?["about"].take())
        };
        let knowledge = Knowledge {
            stats: about("stats")?,
            earlier: about("undoable")?,
            notes: self.toy.notes()?,
            offered,
        };
        let details = self.toy.details()?;
        let mut v = lock(&self.view);
        v.knowledge = Arc::new(knowledge);
        v.details = Arc::new(details);
        Ok(())
    }

    fn lang(&self) -> String {
        lock(&self.view).status.lang.clone()
    }

    fn open_mic(&mut self) {
        self.talked_at = Instant::now();
        if !self.mic_ok || self.settings.muted || self.mic.is_some() {
            return;
        }
        match Mic::open() {
            Ok(mic) => {
                self.mic = Some(mic);
                lock(&self.view).mic_problem.clear();
            }
            Err(e) => {
                let mut v = lock(&self.view);
                (v.mic, v.mic_problem) = (MicState::Problem, format!("{e:#}"));
            }
        }
    }

    fn listen(&mut self) -> Result<()> {
        let mut level = 0.0;
        if let Some(problem) = self.mic.as_ref().and_then(Mic::problem) {
            self.mic = None;
            let mut v = lock(&self.view);
            (v.mic, v.mic_problem) = (MicState::Problem, problem);
        }
        if let Some(mic) = &self.mic {
            let pcm = mic.take();
            if self.toy.mic_started()? {
                self.talked_at = Instant::now();
                let peak = pcm.iter().map(|s| s.unsigned_abs()).max();
                level = peak.map_or_else(|| lock(&self.view).level, |p| f32::from(p) / 32768.0);
                self.toy.feed_mic(&pcm)?;
            } else if self.talked_at.elapsed() > MIC_IDLE {
                self.mic = None;
            }
        }
        lock(&self.view).level = level;
        if self.release_at.is_some_and(|t| Instant::now() >= t) {
            self.release_at = None;
            self.toy.press(Input::SqueezeUp)?;
        }
        Ok(())
    }

    fn play(&mut self) -> Result<()> {
        let stops = self.toy.speaker_stops()?;
        if stops != self.stops {
            self.stops = stops;
            self.speaker.clear();
        }
        let mut pending = self.speaker.pending();
        while pending < AHEAD {
            let pcm = self.toy.drain_audio(AHEAD - pending)?;
            if pcm.is_empty() {
                break;
            }
            pending += pcm.len();
            self.speaker.push(&pcm);
        }
        self.toy.audio_pending(pending)
    }

    fn handle(&mut self, event: Event) {
        match event {
            Event::Log {
                a,
                b,
                id,
                source,
                band,
            } => {
                let who = match a.as_str() {
                    "toy" => Who::Toy,
                    "child" => Who::Child,
                    _ => Who::Brain,
                };
                // The providers' chatter is not part of the talk.
                let shown = ["intent=", "(offline", "(concern", "(LLM"];
                self.remember(&a, &b);
                if a != "llm" || shown.iter().any(|s| b.starts_with(s)) {
                    self.add_line(Line {
                        who,
                        text: b,
                        id,
                        source,
                        band,
                        ..Line::default()
                    });
                }
            }
            Event::Say { a, .. } => lock(&self.view).caption = a,
            Event::Store { a, b } => {
                let result = BASE64
                    .decode(&b)
                    .map_err(Into::into)
                    .and_then(|v| self.store.put(&a, &v));
                self.kept(result);
            }
            Event::Remove { a } => {
                let result = self.store.remove(&a);
                self.kept(result);
            }
            Event::Perf { mut row } => {
                row["at"] = json!(now());
                let result = self.store.append("perf", &row);
                self.kept(result);
            }
            Event::Scenario { event } => self.run_event(&event),
            Event::Hush {} | Event::Unknown => {}
        }
    }

    fn run_event(&mut self, e: &Value) {
        let text = |k: &str| e[k].as_str().unwrap_or_default().to_owned();
        match e["ev"].as_str().unwrap_or_default() {
            "models" => {
                let mut v = lock(&self.view);
                v.runs.asking = false;
                v.runs.models = e["models"].as_array().cloned().unwrap_or_default();
                v.runs.problems = e["problems"]
                    .as_array()
                    .into_iter()
                    .flatten()
                    .map(|p| p.as_str().map_or_else(|| p.to_string(), str::to_owned))
                    .collect();
            }
            "run" => {
                let model = e["llm"]["model"]
                    .as_str()
                    .or(e["llm"]["provider"].as_str())
                    .unwrap_or_default()
                    .to_owned();
                let mut v = lock(&self.view);
                v.runs.running = true;
                v.runs.progress = format!("{} · {model}", text("title"));
            }
            "result" => {
                let result = self.store.keep_run(&e["record"]);
                self.kept(result);
                self.read_runs();
            }
            "done" => {
                let mut v = lock(&self.view);
                v.runs.running = false;
                v.runs.progress = if e["stopped"] == true {
                    "Stopped"
                } else {
                    "Done"
                }
                .into();
            }
            _ => {}
        }
    }

    fn read_runs(&mut self) {
        match self.store.runs(200) {
            Ok(records) => lock(&self.view).runs.records = Arc::new(records),
            Err(e) => self.toast(format!("Cannot read the runs: {e:#}")),
        }
    }

    fn look_time(&self) -> f32 {
        let chosen = self.settings.movement != 0 || self.settings.preview != 0;
        (if chosen {
            self.look_since
        } else {
            self.started
        })
        .elapsed()
        .as_secs_f32()
    }

    fn draw(&mut self) -> Result<bool> {
        let companion = self.settings.companion();
        if self.face_shown != companion.is_none() {
            self.face_shown = companion.is_none();
            self.toy.show_face(self.face_shown)?;
        }
        let Some(character) = companion else {
            let Some(picture) = self.toy.face()? else {
                return Ok(false);
            };
            self.show(Arc::new(picture), None);
            return Ok(true);
        };
        let turn = if self.settings.auto_rotate {
            self.started.elapsed().as_secs_f32() * 0.35
        } else {
            0.0
        };
        let pose = Pose {
            character,
            material: self.settings.material,
            detailed: self.settings.detailed,
            time: self.look_time(),
            rotation: self.settings.rotation.to_radians() + turn,
            preview: self.settings.preview,
            movement: self.settings.movement,
        };
        if self.graphics
            && !self.settings.processor
            && character == 0
            && fur::has_coat(pose.material)
        {
            let bones = match self.fur_bones {
                Some(bones) => bones,
                None => {
                    let mesh = self.toy.fur_mesh()?;
                    let bones = mesh.bones;
                    lock(&self.view).fur_mesh = Some(Arc::new(mesh));
                    *self.fur_bones.insert(bones)
                }
            };
            let frame = self.toy.fur_frame(pose, bones)?;
            self.show(Arc::default(), Some(Arc::new(frame)));
        } else {
            let picture = self.toy.companion(pose)?;
            self.show(Arc::new(picture), None);
        }
        Ok(true)
    }

    fn show(&self, picture: Arc<Picture>, fur: Option<Arc<fur::Frame>>) {
        let mut v = lock(&self.view);
        v.picture = picture;
        v.fur = fur;
        v.pictures += 1;
    }

    fn show_state(&mut self) -> Result<()> {
        self.stated = Instant::now();
        let status = self.toy.status()?;
        let details =
            if lock(&self.view).details.is_null() || self.detailed.elapsed() >= DETAILS_EVERY {
                self.detailed = Instant::now();
                self.show_models()?;
                let health = self.parts.net.readable(self.toy.llm_health()?);
                Some((self.toy.details()?, health))
            } else {
                None
            };
        let voice = self.parts.speech.current(&status.lang).name.clone();
        let mut v = lock(&self.view);
        if self.mic.is_some() {
            v.mic = MicState::Open;
        } else if v.mic == MicState::Open {
            v.mic = MicState::Ready;
        }
        v.status = status;
        v.voice = voice;
        if let Some(problem) = self.parts.speech.problem() {
            v.voice_problem = problem;
        }
        if let Some((details, health)) = details {
            let every = if health["state"] == "offline" {
                CHECK_OFFLINE_EVERY
            } else {
                CHECK_EVERY
            };
            v.details = Arc::new(details);
            v.health = Arc::new(health);
            drop(v);
            if self.checked.elapsed() >= every {
                self.checked = Instant::now();
                self.toy.llm_check()?;
            }
        }
        Ok(())
    }

    fn mark(&mut self, mark: &Mark) -> Result<String> {
        let learns = mark.line.as_ref().is_some_and(|l| l.who == Who::Toy)
            && REASONS.iter().any(|(id, _)| *id == mark.topic);
        let mut answer = "Saved. Thank you!".to_owned();
        if learns && let Some(line) = &mark.line {
            // 0 would mean the last line; an unknown one must not become that.
            let id = if line.id == 0 { u32::MAX } else { line.id };
            answer = self.toy.mark(id, &mark.topic, &mark.note, &mark.better)?;
            if !answer.starts_with("Marked") {
                answer = format!("Saved for people only: {answer}.");
            }
        }
        let details = self.toy.details()?;
        let status = lock(&self.view).status.clone();
        let line = mark.line.clone().unwrap_or_default();
        let row = json!({
            "at": now(),
            "kind": if learns { "mark" } else if mark.line.is_some() { "comment" } else { "general" },
            "category": mark.topic, "text": mark.note, "better": mark.better,
            "line": line.text, "source": line.source,
            "state": {
                "origin": "rust", "version": env!("CARGO_PKG_VERSION"),
                "mode": status.mode, "step": status.step, "lang": status.lang, "band": status.band,
                "settings": self.settings, "profile": details["profile"], "turns": details["turns"], "toy": details["toy"],
                "health": self.toy.llm_health()?,
            },
            "llm": self.toy.llm_trace()?,
            "log": self.recent,
        });
        if let Err(e) = self.store.append("comments", &row) {
            return Ok(format!("Not saved: {e:#}"));
        }
        Ok(answer)
    }

    fn remember(&mut self, who: &str, text: &str) {
        if self.recent.len() == 60 {
            self.recent.pop_front();
        }
        self.recent
            .push_back(json!({ "at": now(), "who": who, "text": text }));
    }

    fn note(&mut self, text: &str) {
        self.remember("llm", text);
        self.add_line(Line {
            who: Who::Brain,
            text: text.to_owned(),
            ..Line::default()
        });
    }

    fn add_line(&mut self, line: Line) {
        self.line_count += 1;
        let mut v = lock(&self.view);
        let lines = Arc::make_mut(&mut v.lines);
        lines.push(Line {
            n: self.line_count,
            at: now(),
            ..line
        });
        let extra = lines.len().saturating_sub(LINES_MAX);
        lines.drain(..extra);
    }

    fn toast(&self, text: String) {
        lock(&self.view).toast = Some((text, Instant::now()));
    }

    fn toast_if(&self, text: String) {
        if !text.is_empty() {
            self.toast(text);
        }
    }

    /// Shows whether the last thing to save was saved.
    fn kept(&self, result: Result<()>) {
        lock(&self.view).storage_problem =
            result.err().map(|e| format!("{e:#}")).unwrap_or_default();
    }

    fn save_settings(&mut self) {
        if self.unsaved.take().is_none() {
            return;
        }
        self.kept(
            serde_json::to_string_pretty(&self.settings)
                .map_err(Into::into)
                .and_then(|j| self.store.save_settings(&j)),
        );
    }

    /// Feeds recorded sound as if from the microphone; for scripted talks.
    ///
    /// # Errors
    ///
    /// When the toy crashed.
    pub fn hear(&mut self, pcm: &[i16]) -> Result<()> {
        self.toy.use_mic(true)?;
        self.toy.press(Input::SqueezeDown)?;
        for part in pcm.chunks(160) {
            self.toy.feed_mic(part)?;
            self.step()?;
            std::thread::sleep(TICK);
        }
        self.toy.press(Input::SqueezeUp)
    }
}

/// The text of a saved toy, or why not.
fn read_toy(path: &std::path::Path) -> Result<String, String> {
    let size = std::fs::metadata(path).map_err(|e| format!("Cannot read the file: {e}"))?;
    if size.len() > TOY_FILE_MAX {
        return Err("The file is too big to be a saved toy.".into());
    }
    std::fs::read_to_string(path).map_err(|e| format!("Cannot read the file: {e}"))
}

/// When the picture after the one of `due` is due. Counted from `due` and not
/// from `now`: the toy ticks every 10 ms, so waiting anew after each picture
/// would make 33 ms into 40. After a pause the missed pictures are skipped.
fn due_after(due: Instant, now: Instant) -> Instant {
    let next = due + PICTURE_EVERY;
    if next > now {
        next
    } else {
        now + PICTURE_EVERY
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn thirty_pictures_a_second_in_ticks_of_ten_milliseconds() {
        let start = Instant::now();
        let mut due = start;
        let mut pictures = 0;
        for tick in 0..1000 {
            let now = start + TICK * tick;
            if now >= due {
                due = due_after(due, now);
                pictures += 1;
            }
        }
        assert!((300..=304).contains(&pictures), "{pictures} in 10 seconds");
    }

    #[test]
    fn a_pause_is_not_made_up_for() {
        let due = Instant::now();
        let now = due + Duration::from_secs(5);
        assert_eq!(due_after(due, now), now + PICTURE_EVERY);
    }
}
