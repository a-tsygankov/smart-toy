//! The window: the toy on the left, the conversation on the right.

use std::time::{Duration, Instant};

use anyhow::{Result, anyhow};
use eframe::egui::{
    self, Align, Button, CentralPanel, Color32, ColorImage, ComboBox, Key, Layout, Panel, RichText,
    ScrollArea, Sense, Slider, TextEdit, TextureHandle, TextureOptions, Ui, Vec2, Window,
};

use crate::host::lock;
use crate::runs::RunsPanel;
use crate::session::{Command, Line, Mark, MicState, REASONS, Remote, Session, TOPICS, View, Who};
use crate::settings::{BANDS, CHARACTERS, MATERIALS, MOVEMENTS, PITCH, PREVIEWS, Settings};

const GOOD: Color32 = Color32::from_rgb(46, 160, 87);
const ACTIVE: Color32 = Color32::from_rgb(214, 64, 69);
const WARN: Color32 = Color32::from_rgb(207, 138, 22);
const QUIET: Color32 = Color32::GRAY;
const NOTE_MAX: usize = 500;
/// Panels open below the bar.
const PANEL_AT: [f32; 2] = [16.0, 72.0];
const TOAST: Duration = Duration::from_secs(6);

/// Opens the window; returns when it closes.
///
/// # Errors
///
/// When the system gives no window.
pub fn run(session: Session, remote: Remote) -> Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([1120.0, 760.0])
            .with_min_inner_size([760.0, 560.0]),
        ..Default::default()
    };
    eframe::run_native(
        "Smart toy simulator (Rust)",
        options,
        Box::new(move |cc| {
            let ctx = cc.egui_ctx.clone();
            let toy = std::thread::Builder::new()
                .name("toy".into())
                .spawn(move || session.run(move || ctx.request_repaint()))?;
            Ok(Box::new(App::new(remote, Some(toy))))
        }),
    )
    .map_err(|e| anyhow!("the window: {e}"))
}

/// The talk button: hold it, or press briefly to start and again to stop.
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
enum Talk {
    #[default]
    Off,
    Held(Instant),
    Latched(Instant),
    /// Pressed to stop; waits for the finger to lift.
    Ending,
}

impl Talk {
    const BRIEF: Duration = Duration::from_millis(350);

    /// Takes whether the button is down now; returns what to tell the toy.
    fn update(&mut self, down: bool, now: Instant) -> Option<Command> {
        let (next, command) = match (*self, down) {
            (Self::Off, true) => (Self::Held(now), Some(Command::Squeeze)),
            (Self::Held(since), false) if now - since < Self::BRIEF => (Self::Latched(now), None),
            (Self::Held(_), false) => (Self::Off, Some(Command::Release)),
            (Self::Latched(_), true) => (Self::Ending, Some(Command::Release)),
            (Self::Ending, false) => (Self::Off, None),
            (same, _) => (same, None),
        };
        *self = next;
        command
    }

    fn is_on(self) -> bool {
        matches!(self, Self::Held(_) | Self::Latched(_))
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Sheet {
    Settings,
    Memory,
    Runs,
    Help,
}

struct App {
    remote: Remote,
    toy: Option<std::thread::JoinHandle<()>>,
    settings: Settings,
    texture: Option<TextureHandle>,
    shown: u64,
    talk: Talk,
    typed: String,
    mark: Option<Mark>,
    sheet: Option<Sheet>,
    restart_asked: Option<Instant>,
    runs: RunsPanel,
}

impl App {
    fn new(remote: Remote, toy: Option<std::thread::JoinHandle<()>>) -> Self {
        Self {
            settings: remote.settings.clone(),
            remote,
            toy,
            texture: None,
            shown: 0,
            talk: Talk::Off,
            typed: String::new(),
            mark: None,
            sheet: None,
            restart_asked: None,
            runs: RunsPanel::default(),
        }
    }

    fn show_toy(&mut self, ui: &mut Ui, view: &View) {
        if view.pictures != self.shown && view.picture.width > 0 {
            self.shown = view.pictures;
            let p = &view.picture;
            let image = ColorImage::from_rgba_unmultiplied([p.width, p.height], &p.rgba);
            match &mut self.texture {
                Some(t) => t.set(image, TextureOptions::LINEAR),
                None => {
                    self.texture = Some(ui.ctx().load_texture("toy", image, TextureOptions::LINEAR))
                }
            }
        }
        let side = ui
            .available_width()
            .min((ui.available_height() - 190.0).max(200.0));
        ui.vertical_centered(|ui| {
            let Some(texture) = &self.texture else {
                ui.allocate_space(Vec2::splat(side));
                return;
            };
            let round = if self.settings.companion().is_none() {
                side / 2.0
            } else {
                12.0
            };
            let image = egui::Image::new((texture.id(), Vec2::splat(side)))
                .corner_radius(round)
                .sense(Sense::click_and_drag())
                .alt_text("The toy");
            let response = ui
                .add(image)
                .on_hover_text("Click to tap the toy. Drag to turn it.");
            if response.clicked()
                && let Some(at) = response.interact_pointer_pos()
            {
                self.remote.send(Command::Tap);
                let spot = (at - response.rect.min) / side;
                if self.settings.character == "trumbo"
                    && (spot.x - 0.5).abs() > 0.17
                    && spot.y < 0.55
                {
                    let facing = self.settings.rotation.to_radians().cos().signum();
                    self.remote
                        .send(Command::TouchEar(((spot.x - 0.5).signum() * facing) as i32));
                }
            }
            let turned = response.drag_delta().x;
            if response.dragged() && turned != 0.0 && self.settings.companion().is_some() {
                self.settings.rotation = (self.settings.rotation + turned / side * 280.0 + 180.0)
                    .rem_euclid(360.0)
                    - 180.0;
                self.remote.send(Command::Settings(self.settings.clone()));
            }
        });
    }

    fn show_talk(&mut self, ui: &mut Ui, view: &View) {
        let muted = view.status.muted;
        let why = match view.mic {
            _ if muted => Some("The microphone is off. Unmute, or type."),
            MicState::Missing => Some("This computer has no microphone: type what the child says."),
            MicState::NoRecognizer => Some(
                "Speech recognition is not downloaded (toy/tools/get-stt.sh): type what the child says.",
            ),
            _ => None,
        };
        let text = match self.talk {
            Talk::Latched(_) => "Listening… press to finish",
            Talk::Held(_) => "Listening… let go to finish",
            _ => "Hold to talk (Space)",
        };
        let mut button = Button::new(RichText::new(text).size(18.0)).sense(Sense::click_and_drag());
        if self.talk.is_on() {
            button = button.fill(ACTIVE);
        }
        let size = Vec2::new(ui.available_width(), 46.0);
        let response = ui
            .add_enabled_ui(why.is_none(), |ui| ui.add_sized(size, button))
            .inner;
        let response = response.on_disabled_hover_text(why.unwrap_or_default());
        // Space writes a space in a text field and presses a focused button.
        let free = ui.memory(|m| m.focused().is_none());
        let space = free && ui.input(|i| i.key_down(Key::Space));
        let now = Instant::now();
        if why.is_some() {
            if self.talk.is_on() {
                self.remote.send(Command::Release);
            }
            self.talk = Talk::Off;
        } else if let Some(command) = self
            .talk
            .update(response.is_pointer_button_down_on() || space, now)
        {
            self.remote.send(command);
        }
        // The toy stops listening by itself after a long while, or on Stop.
        if let Talk::Latched(since) = self.talk
            && now - since > Duration::from_secs(1)
            && view.status.mode != "listening"
        {
            self.talk = Talk::Off;
            self.remote.send(Command::Release);
        }
        if self.talk.is_on() {
            ui.add(
                egui::ProgressBar::new(view.level.sqrt())
                    .desired_height(6.0)
                    .fill(ACTIVE),
            );
        } else {
            ui.add_space(6.0 + ui.spacing().item_spacing.y);
        }
        ui.horizontal(|ui| {
            if ui
                .button("Stop")
                .on_hover_text("The toy falls silent at once.")
                .clicked()
            {
                self.talk = Talk::Off;
                self.remote.send(Command::Stop);
            }
            let mute = if muted { "Unmute" } else { "Mute" };
            if ui
                .selectable_label(muted, mute)
                .on_hover_text("Switches the microphone off, like the switch on the toy.")
                .clicked()
            {
                self.remote.send(Command::Mute(!muted));
            }
            let sure = self
                .restart_asked
                .is_some_and(|t| t.elapsed() < Duration::from_secs(4));
            let restart = if sure {
                "Press again to restart"
            } else {
                "Restart"
            };
            if ui
                .button(restart)
                .on_hover_text("The toy forgets the child and starts again from hello.")
                .clicked()
            {
                if sure {
                    self.remote.send(Command::Restart);
                }
                self.restart_asked = (!sure).then_some(now);
            }
        });
    }

    fn show_health(&mut self, ui: &mut Ui, view: &View) {
        ui.horizontal_wrapped(|ui| {
            let mode = match view.status.mode.as_str() {
                "listening" => ("Listening", ACTIVE),
                "thinking" => ("Thinking", GOOD),
                "speaking" => ("Speaking", GOOD),
                "resting" => ("Resting", WARN),
                _ => ("Waiting", GOOD),
            };
            light(ui, "Toy", mode.0, mode.1, "What the toy is doing.");
            let mood = if view.status.mood == "neutral" {
                "calm"
            } else {
                &view.status.mood
            };
            light(ui, "Mood", mood, GOOD, "The mood on the toy's face.");
            let (model, colour, details) = model_light(view);
            if light(ui, "LLM", &model, colour, &details).clicked() {
                self.remote.send(Command::CheckModels);
            }
            let (mic, colour) = match view.mic {
                _ if view.status.muted => ("muted", WARN),
                MicState::Ready => ("ready", GOOD),
                MicState::Open => ("on", ACTIVE),
                MicState::Missing => ("none, type", WARN),
                MicState::NoRecognizer => ("no recognition, type", WARN),
                MicState::Problem => ("problem", ACTIVE),
            };
            let hint = if view.mic_problem.is_empty() {
                "It opens when you talk and closes soon after."
            } else {
                &view.mic_problem
            };
            light(ui, "Microphone", mic, colour, hint);
            let (colour, hint) = if view.voice_problem.is_empty() {
                (GOOD, "Which voice speaks for the toy.")
            } else {
                (WARN, view.voice_problem.as_str())
            };
            light(ui, "Voice", &view.voice, colour, hint);
            if view.storage_problem.is_empty() {
                light(
                    ui,
                    "Memory",
                    "saved",
                    GOOD,
                    "What the toy learned is on this computer.",
                );
            } else {
                light(ui, "Memory", "not saved", ACTIVE, &view.storage_problem);
            }
        });
    }

    fn show_conversation(&mut self, ui: &mut Ui, view: &View) {
        ui.horizontal(|ui| {
            let send = |app: &mut Self| {
                let text = app.typed.trim();
                if !text.is_empty() {
                    app.remote.send(Command::Say(text.to_owned()));
                    app.typed.clear();
                }
            };
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if ui.button("Say").clicked() {
                    send(self);
                }
                let field = TextEdit::singleline(&mut self.typed)
                    .hint_text("Type what the child says")
                    .char_limit(NOTE_MAX)
                    .desired_width(f32::INFINITY);
                let response = ui.add(field);
                if response.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter)) {
                    send(self);
                    response.request_focus();
                }
            });
        });
        ui.separator();
        ScrollArea::vertical()
            .auto_shrink(false)
            .stick_to_bottom(true)
            .show(ui, |ui| {
                for line in view.lines.iter() {
                    self.show_line(ui, line);
                }
            });
    }

    fn show_line(&mut self, ui: &mut Ui, line: &Line) {
        let (who, colour) = match line.who {
            Who::Toy => ("Toy", GOOD),
            Who::Child => ("Child", Color32::from_rgb(64, 125, 214)),
            Who::Brain => ("Brain", QUIET),
        };
        // No height of its own: the words decide it.
        let row = Vec2::new(ui.available_width(), 0.0);
        ui.allocate_ui_with_layout(row, Layout::right_to_left(Align::Min), |ui| {
            if ui
                .small_button("Mark")
                .on_hover_text("Say what is wrong with this line.")
                .clicked()
            {
                let topic = if line.who == Who::Toy {
                    REASONS[0].0
                } else {
                    TOPICS[0].0
                };
                self.mark = Some(Mark {
                    line: Some(line.clone()),
                    topic: topic.into(),
                    ..Mark::default()
                });
            }
            let words = Vec2::new(ui.available_width(), 0.0);
            ui.allocate_ui_with_layout(
                words,
                Layout::left_to_right(Align::Min).with_main_wrap(true),
                |ui| {
                    ui.set_width(words.x);
                    ui.colored_label(colour, RichText::new(who).strong());
                    let text = RichText::new(&line.text);
                    ui.label(if line.who == Who::Brain {
                        text.weak().small()
                    } else {
                        text
                    });
                },
            );
        });
    }

    fn show_mark(&mut self, ctx: &egui::Context) {
        let Some(mark) = &mut self.mark else { return };
        let (mut open, mut done) = (true, false);
        Window::new("Mark this")
            .default_pos(PANEL_AT)
            .open(&mut open)
            .collapsible(false)
            .default_width(420.0)
            .show(ctx, |ui| {
                let of_toy = mark.line.as_ref().is_some_and(|l| l.who == Who::Toy);
                match &mark.line {
                    Some(line) => ui.label(format!("“{}”", line.text)),
                    None => ui.label("About this moment, not one line."),
                };
                ui.horizontal_wrapped(|ui| {
                    let reasons = if of_toy { &REASONS[..] } else { &[] };
                    for (id, label) in reasons.iter().chain(&TOPICS) {
                        ui.selectable_value(&mut mark.topic, (*id).to_owned(), *label);
                    }
                });
                ui.label("What happened");
                ui.add(
                    TextEdit::multiline(&mut mark.note)
                        .desired_rows(3)
                        .char_limit(NOTE_MAX)
                        .desired_width(f32::INFINITY),
                );
                let learns = of_toy && REASONS.iter().any(|(id, _)| *id == mark.topic);
                if learns {
                    ui.label("What the toy should have said (optional)");
                    ui.add(
                        TextEdit::singleline(&mut mark.better)
                            .char_limit(NOTE_MAX)
                            .desired_width(f32::INFINITY),
                    );
                }
                let ready = learns || !mark.note.trim().is_empty();
                ui.horizontal(|ui| {
                    done = ui
                        .add_enabled(ready, Button::new("Save"))
                        .on_disabled_hover_text("Write what happened first.")
                        .clicked();
                    ui.weak("Kept on this computer with the last lines of the talk.");
                });
            });
        if done {
            if let Some(mark) = self.mark.take() {
                self.remote.send(Command::Mark(mark));
            }
        } else if !open {
            self.mark = None;
        }
    }

    fn show_settings(&mut self, ui: &mut Ui, view: &View) {
        let before = self.settings.clone();
        let mut lang = if view.status.lang.is_empty() {
            "ru".to_owned()
        } else {
            view.status.lang.clone()
        };
        let was = lang.clone();
        pick(
            ui,
            "Language",
            &mut lang,
            &[("ru", "Русский"), ("en", "English")],
        );
        if lang != was {
            self.remote.send(Command::Lang(lang.clone()));
        }
        let mut band = view.details["profile"]["bandOverride"]
            .as_str()
            .unwrap_or_default()
            .to_owned();
        let band_was = band.clone();
        pick(ui, "Talk as for age", &mut band, &BANDS);
        if band != band_was {
            self.remote.send(Command::Band(band));
        }
        ui.separator();
        for (title, code, names) in [
            ("Russian voice", "ru", &self.remote.voices_ru),
            ("English voice", "en", &self.remote.voices_en),
        ] {
            let chosen = self.settings.voice_mut(code);
            // No choice, or a voice that is gone, means the first one.
            if !names.iter().any(|(id, _)| id == chosen)
                && let Some((first, _)) = names.first()
            {
                chosen.clone_from(first);
            }
            pick(ui, title, chosen, names);
        }
        ui.add(Slider::new(&mut self.settings.pitch, PITCH).text("Pitch, semitones"));
        ui.separator();
        pick(ui, "Character", &mut self.settings.character, &CHARACTERS);
        ui.add_enabled_ui(self.settings.companion().is_some(), |ui| {
            pick(ui, "Coat", &mut self.settings.material, &MATERIALS);
            let numbered =
                |names: &[&'static str]| (0i32..).zip(names.iter().copied()).collect::<Vec<_>>();
            pick(
                ui,
                "Movement",
                &mut self.settings.movement,
                &numbered(&MOVEMENTS),
            );
            pick(
                ui,
                "Show as if",
                &mut self.settings.preview,
                &numbered(&PREVIEWS),
            );
            ui.checkbox(&mut self.settings.detailed, "Detailed picture");
            ui.checkbox(&mut self.settings.auto_rotate, "Turn slowly");
            ui.add(
                Slider::new(&mut self.settings.rotation, -180.0..=180.0)
                    .suffix("°")
                    .fixed_decimals(0)
                    .text("Turned by"),
            );
        });
        if self.settings != before {
            self.remote.send(Command::Settings(self.settings.clone()));
        }
    }

    fn show_sheet(&mut self, ctx: &egui::Context, view: &View) {
        let Some(sheet) = self.sheet else { return };
        let mut open = true;
        let (title, width) = match sheet {
            Sheet::Settings => ("Settings", 360.0),
            Sheet::Memory => ("What the toy remembers", 420.0),
            Sheet::Runs => ("Conversations", 760.0),
            Sheet::Help => ("Help", 460.0),
        };
        Window::new(title)
            .default_pos(PANEL_AT)
            .open(&mut open)
            .default_width(width)
            .vscroll(sheet != Sheet::Runs)
            .show(ctx, |ui| match sheet {
                Sheet::Settings => self.show_settings(ui, view),
                Sheet::Memory => show_memory(ui, view),
                Sheet::Runs => self.runs.show(ui, &self.remote, view),
                Sheet::Help => show_help(ui),
            });
        if !open {
            self.sheet = None;
        }
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut Ui, _frame: &mut eframe::Frame) {
        let view = lock(&self.remote.view).clone();
        let ctx = ui.ctx().clone();
        Panel::top("bar").show(ui, |ui| {
            ui.add_space(4.0);
            ui.horizontal(|ui| {
                for (sheet, label) in [
                    (Sheet::Settings, "Settings"),
                    (Sheet::Memory, "Memory"),
                    (Sheet::Runs, "Conversations"),
                    (Sheet::Help, "Help"),
                ] {
                    if ui
                        .selectable_label(self.sheet == Some(sheet), label)
                        .clicked()
                    {
                        self.sheet = (self.sheet != Some(sheet)).then_some(sheet);
                    }
                }
                if ui.button("Mark this moment").clicked() {
                    self.mark = Some(Mark {
                        topic: "behaviour".into(),
                        ..Mark::default()
                    });
                }
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    ui.weak(concat!("version ", env!("CARGO_PKG_VERSION")));
                });
            });
            self.show_health(ui, &view);
            ui.add_space(4.0);
        });
        if let Some(why) = &view.fatal {
            Panel::top("fatal").show(ui, |ui| {
                ui.colored_label(ACTIVE, format!("The toy stopped: {why}"));
                ui.label("What it remembered is saved. Close the window and start again.");
            });
        }
        let toast = view.toast.as_ref().filter(|(_, at)| at.elapsed() < TOAST);
        if let Some((text, _)) = toast {
            Panel::bottom("toast").show(ui, |ui| ui.label(text));
        }
        Panel::left("toy")
            .default_size(500.0)
            .min_size(320.0)
            .show(ui, |ui| {
                ui.add_space(8.0);
                self.show_toy(ui, &view);
                ui.add_space(4.0);
                // A fixed height, so the buttons stay put while captions change.
                ScrollArea::vertical()
                    .id_salt("caption")
                    .max_height(64.0)
                    .min_scrolled_height(64.0)
                    .auto_shrink(false)
                    .show(ui, |ui| {
                        ui.vertical_centered(|ui| {
                            ui.label(RichText::new(&view.caption).size(16.0))
                        });
                    });
                self.show_talk(ui, &view);
            });
        CentralPanel::default().show(ui, |ui| self.show_conversation(ui, &view));
        self.show_sheet(&ctx, &view);
        self.show_mark(&ctx);
        ctx.request_repaint_after(Duration::from_millis(500));
    }

    fn on_exit(&mut self) {
        self.remote.send(Command::Quit);
        if let Some(toy) = self.toy.take() {
            // It ends within a tick; it already told the window if it broke.
            let _ = toy.join();
        }
    }
}

fn light(ui: &mut Ui, label: &str, value: &str, colour: Color32, hint: &str) -> egui::Response {
    ui.scope(|ui| {
        ui.spacing_mut().item_spacing.x = 4.0;
        let (rect, _) = ui.allocate_exact_size(Vec2::splat(10.0), Sense::hover());
        ui.painter().circle_filled(rect.center(), 4.0, colour);
        ui.add(
            egui::Label::new(RichText::new(format!("{label}: {value}")).small())
                .sense(Sense::click()),
        )
        .on_hover_text(hint)
    })
    .inner
}

/// The model that answers now, its colour, and the state of all of them.
fn model_light(view: &View) -> (String, Color32, String) {
    let list = view.health["providers"]
        .as_array()
        .map(Vec::as_slice)
        .unwrap_or_default();
    let text = |p: &serde_json::Value, k: &str| p[k].as_str().unwrap_or_default().to_owned();
    let details: Vec<String> = list
        .iter()
        .map(|p| {
            format!(
                "{}: {} {}",
                text(p, "name"),
                text(p, "state"),
                text(p, "model").rsplit('/').next().unwrap_or_default()
            )
        })
        .collect();
    let details = if details.is_empty() {
        "No model is set up: the toy follows its own script.".to_owned()
    } else {
        format!("{}\nClick to check again.", details.join("\n"))
    };
    if list.is_empty() {
        return ("script only".into(), WARN, details);
    }
    match list.iter().find(|p| p["state"] == "ready") {
        Some(p) => {
            let model = text(p, "model");
            let short = model.rsplit('/').next().unwrap_or_default();
            (
                if short.is_empty() {
                    text(p, "name")
                } else {
                    short.to_owned()
                },
                GOOD,
                details,
            )
        }
        None if view.health["state"] == "unchecked" => ("checking…".into(), QUIET, details),
        None => ("not answering, script only".into(), WARN, details),
    }
}

/// A list to choose one of.
fn pick<T: Clone + PartialEq, K: Clone + Into<T>, L: AsRef<str>>(
    ui: &mut Ui,
    title: &str,
    value: &mut T,
    all: &[(K, L)],
) {
    let shown = all
        .iter()
        .find(|(id, _)| id.clone().into() == *value)
        .map_or("", |(_, l)| l.as_ref());
    ComboBox::from_label(title)
        .selected_text(shown)
        .width(200.0)
        .show_ui(ui, |ui| {
            for (id, label) in all {
                ui.selectable_value(value, id.clone().into(), label.as_ref());
            }
        });
}

fn show_memory(ui: &mut Ui, view: &View) {
    let p = &view.details["profile"];
    egui::Grid::new("profile")
        .num_columns(2)
        .striped(true)
        .show(ui, |ui| {
            for (label, key) in [
                ("Child", "child"),
                ("Toy's name", "toy"),
                ("Age", "age"),
                ("Birthday", "birthday"),
                ("Favourite colour", "colour"),
                ("Favourite animal", "animal"),
                ("Talks as for", "band"),
            ] {
                let value = match &p[key] {
                    serde_json::Value::String(s) if !s.is_empty() => s.clone(),
                    serde_json::Value::Number(n) if n.as_i64() != Some(0) => n.to_string(),
                    _ => "not known yet".into(),
                };
                ui.label(label);
                ui.label(value);
                ui.end_row();
            }
        });
    let memories = p["memories"]
        .as_array()
        .map(Vec::as_slice)
        .unwrap_or_default();
    ui.separator();
    if memories.is_empty() {
        ui.weak("No other memories yet.");
    }
    for m in memories {
        ui.label(format!(
            "• {} ({})",
            m["text"].as_str().unwrap_or_default(),
            m["day"].as_str().unwrap_or_default()
        ));
    }
    ui.weak(format!("{} marks the toy learned from.", view.status.marks));
}

fn show_help(ui: &mut Ui) {
    for (title, text) in [
        (
            "Talk",
            "Hold the button or Space, speak, let go. Or press briefly to start and again to finish.",
        ),
        (
            "Type",
            "The box above the conversation says what the child would say. It works while muted, too.",
        ),
        (
            "The toy",
            "Click it to tap it; Trumbo's ears answer too. Drag to turn it.",
        ),
        (
            "Mark",
            "Reasons such as Too hard teach the toy. Everything else is a note for people.",
        ),
        (
            "Conversations",
            "Play written conversations to the models you choose. The toy learns nothing from them.",
        ),
        (
            "Privacy",
            "Sound, recognition, the voice and everything the toy remembers stay on this computer. \
             Only text goes to an online model, and only if you set up a key for one.",
        ),
    ] {
        ui.label(RichText::new(title).strong());
        ui.label(text);
        ui.add_space(6.0);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    use crate::net::Net;
    use crate::secrets::Secrets;
    use crate::session::Options;
    use egui_kittest::Harness;
    use egui_kittest::kittest::Queryable as _;

    /// The real window over a real toy, without a screen, sound or models.
    fn window(data: &std::path::Path, size: Vec2) -> Harness<'static, App> {
        let options = Options {
            data: data.to_owned(),
            models: None,
            local_llm: None,
            local_model: String::new(),
            silent: true,
            seed: Some(1),
        };
        let (session, remote) =
            Session::start(options, Net::new(Secrets::default(), None)).unwrap();
        let toy = std::thread::spawn(move || session.run(|| ()));
        Harness::builder()
            .with_size(size)
            .with_max_steps(8)
            .build_eframe(|_| App::new(remote, Some(toy)))
    }

    /// Draws until `ready`, for a minute at most.
    fn wait(h: &mut Harness<'_, App>, what: &str, ready: impl Fn(&Harness<'_, App>) -> bool) {
        let began = Instant::now();
        while !ready(h) {
            assert!(
                began.elapsed() < Duration::from_secs(60),
                "waited too long for {what}"
            );
            h.step();
            std::thread::sleep(Duration::from_millis(15));
        }
    }

    /// Keeps a picture for a person to look at, when a folder is named.
    fn picture(h: &mut Harness<'_, App>, name: &str) {
        if let Some(dir) = std::env::var_os("TOY_PICTURES") {
            h.render()
                .unwrap()
                .save(std::path::Path::new(&dir).join(format!("{name}.png")))
                .unwrap();
        }
    }

    fn view(h: &Harness<'_, App>) -> View {
        lock(&h.state().remote.view).clone()
    }

    #[test]
    fn a_typed_talk_is_answered_and_a_mark_is_saved() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1120.0, 760.0));
        wait(&mut h, "the greeting", |h| {
            view(h).status.mode == "idle" && view(h).lines.len() > 1
        });
        h.get_by_role(egui::accesskit::Role::TextInput).focus();
        h.step();
        h.get_by_role(egui::accesskit::Role::TextInput)
            .type_text("Маша");
        h.step();
        h.key_press(Key::Enter);
        wait(&mut h, "the answer", |h| {
            let v = view(h);
            let child = v
                .lines
                .iter()
                .position(|l| l.who == Who::Child && l.text == "Маша");
            child.is_some_and(|i| v.lines[i..].iter().any(|l| l.who == Who::Toy))
        });
        wait(&mut h, "the picture", |h| h.state().texture.is_some());
        h.run_steps(3);
        picture(&mut h, "talk");

        h.get_all_by_label("Mark").last().unwrap().click();
        h.run_steps(3);
        h.get_by_label("Too hard").click();
        h.run_steps(2);
        picture(&mut h, "mark");
        h.get_by_label("Save").click();
        wait(&mut h, "the mark", |h| view(h).toast.is_some());
        let saved = std::fs::read_to_string(dir.path().join("comments.jsonl")).unwrap();
        assert!(saved.contains("\"category\":\"too_hard\""), "{saved}");
        eframe::App::on_exit(h.state_mut());
    }

    #[test]
    fn choices_are_saved_when_the_window_closes() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1120.0, 760.0));
        h.get_by_label("Settings").click();
        h.run_steps(3);
        h.get_by_label("Turn slowly").click();
        h.run_steps(3);
        picture(&mut h, "settings");
        h.get_by_label("Mute").click();
        wait(&mut h, "mute", |h| view(h).status.muted);
        eframe::App::on_exit(h.state_mut());
        let saved: Settings = Settings::parse(
            std::fs::read_to_string(dir.path().join("settings.json"))
                .ok()
                .as_deref(),
        );
        assert!(saved.auto_rotate && saved.muted);
    }

    #[test]
    fn every_panel_opens_even_in_the_smallest_window() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(760.0, 560.0));
        wait(&mut h, "the picture", |h| h.state().texture.is_some());
        for (name, sheet) in [
            ("Memory", Sheet::Memory),
            ("Conversations", Sheet::Runs),
            ("Help", Sheet::Help),
        ] {
            h.get_all_by_label(name).next().unwrap().click();
            h.run_steps(4);
            assert_eq!(h.state().sheet, Some(sheet));
            picture(&mut h, &name.to_lowercase());
        }
        eframe::App::on_exit(h.state_mut());
    }

    fn after(t: Instant, ms: u64) -> Instant {
        t + Duration::from_millis(ms)
    }

    #[test]
    fn holding_talks_until_the_release() {
        let (mut talk, t) = (Talk::Off, Instant::now());
        assert!(matches!(talk.update(true, t), Some(Command::Squeeze)));
        assert!(talk.update(true, after(t, 900)).is_none());
        assert!(matches!(
            talk.update(false, after(t, 1000)),
            Some(Command::Release)
        ));
        assert_eq!(talk, Talk::Off);
    }

    #[test]
    fn a_brief_press_talks_until_the_next_one() {
        let (mut talk, t) = (Talk::Off, Instant::now());
        talk.update(true, t);
        assert!(talk.update(false, after(t, 100)).is_none());
        assert!(talk.is_on());
        assert!(matches!(
            talk.update(true, after(t, 3000)),
            Some(Command::Release)
        ));
        assert!(
            talk.update(true, after(t, 3050)).is_none(),
            "one press must not start again"
        );
        assert!(talk.update(false, after(t, 3100)).is_none());
        assert_eq!(talk, Talk::Off);
    }
}
