//! The window, laid out like the other simulators (`sim-ui`): lights on top, the
//! toy with its buttons on the left, the conversation on the right.

use std::collections::HashSet;
use std::time::{Duration, Instant};

use anyhow::{Result, anyhow};
use eframe::egui::{
    self, Align, Align2, CentralPanel, Color32, ColorImage, FontId, Frame, Id, Key, Layout, Margin,
    Modal, Popup, Rect, RichText, ScrollArea, Sense, Slider, Stroke, StrokeKind, TextEdit,
    TextureHandle, TextureId, TextureOptions, ThemePreference, Ui, UiBuilder, Vec2, pos2, vec2,
};
use eframe::egui_wgpu::RenderState;
#[cfg(windows)]
use eframe::egui_wgpu::WgpuSetup;

use crate::fur::Fur;
use crate::hints;
use crate::host::lock;
use crate::knowledge::KnowledgePanel;
use crate::look::{self, Level, Look, bold};
use crate::model_panel::ModelPanel;
use crate::runs::RunsPanel;
use crate::session::{Command, Line, Mark, MicState, REASONS, Remote, Session, TOPICS, View, Who};
use crate::settings::{
    BANDS, CHARACTERS, FACES, MATERIALS, MOVEMENTS, PITCH, PREVIEWS, SCREENS, Settings, THEMES,
};

const TITLE: &str = "Smart toy simulator";
const NOTE_MAX: usize = 500;
const TOAST: Duration = Duration::from_secs(6);
/// The second press of Restart must come within this time.
const SURE: Duration = Duration::from_secs(3);
const PAD: f32 = 16.0;

/// Opens the window; returns when it closes.
///
/// # Errors
///
/// When the system gives no window.
pub fn run(session: Session, remote: Remote) -> Result<()> {
    let viewport = egui::ViewportBuilder::default()
        .with_title(TITLE)
        .with_inner_size([1200.0, 800.0])
        .with_min_inner_size([760.0, 560.0]);
    #[cfg(windows)]
    if !crate::plain::has_chip() {
        return crate::plain::run(viewport, move |ctx| App::start(ctx, None, session, remote));
    }
    let options = eframe::NativeOptions {
        viewport,
        ..Default::default()
    };
    #[cfg(windows)]
    let options = {
        let mut options = options;
        if let WgpuSetup::CreateNew(new) = &mut options.wgpu_options.wgpu_setup {
            new.instance_descriptor.backends = crate::plain::interfaces();
        }
        options
    };
    eframe::run_native(
        TITLE,
        options,
        Box::new(move |cc| {
            let graphics = cc.wgpu_render_state.clone();
            Ok(Box::new(App::start(
                &cc.egui_ctx,
                graphics,
                session,
                remote,
            )?))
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
    Memory,
    Runs,
    Settings,
    Help,
    /// Opened from the settings and the LLM light, without a button of its own.
    Models,
}

impl Sheet {
    const ALL: [(Self, &str, &str); 4] = [
        (Self::Memory, "memory", "Memory and marks"),
        (Self::Runs, "compare", "Conversations"),
        (Self::Settings, "gear", "Settings"),
        (Self::Help, "help", "Help"),
    ];
}

/// A light of the header.
struct Light {
    label: &'static str,
    value: String,
    level: Level,
    about: String,
    meter: Option<f32>,
}

pub(crate) struct App {
    remote: Remote,
    toy: Option<std::thread::JoinHandle<()>>,
    settings: Settings,
    graphics: Option<RenderState>,
    fur: Option<Fur>,
    /// A picture the processor drew.
    picture: Option<TextureHandle>,
    texture: Option<TextureId>,
    shown: u64,
    talk: Talk,
    typed: String,
    mark: Option<Mark>,
    marked: HashSet<u64>,
    sheet: Option<Sheet>,
    restart_asked: Option<Instant>,
    to_newest: bool,
    runs: RunsPanel,
    knowledge: KnowledgePanel,
    models: ModelPanel,
    /// The picture has the whole window.
    enlarged: bool,
}

impl App {
    /// The window's contents, with the toy running behind them.
    pub(crate) fn start(
        ctx: &egui::Context,
        graphics: Option<RenderState>,
        session: Session,
        remote: Remote,
    ) -> Result<Self> {
        let window = ctx.clone();
        // Asked for "now", egui draws twice. The toy has a new picture soon anyway.
        let changed = move || window.request_repaint_after(Duration::from_millis(1));
        let toy = std::thread::Builder::new()
            .name("toy".into())
            .spawn(move || session.run(changed))?;
        Ok(Self::new(ctx, graphics, remote, Some(toy)))
    }

    fn new(
        ctx: &egui::Context,
        graphics: Option<RenderState>,
        remote: Remote,
        toy: Option<std::thread::JoinHandle<()>>,
    ) -> Self {
        look::dress(ctx);
        let settings = remote.settings.clone();
        dye(ctx, &settings.theme);
        hints::choose(ctx, &settings.hints);
        // Without a graphics chip Linux imitates one on the processor. The
        // toy's own picture costs much less than fur there. Drivers with no
        // more than OpenGL may be unable to draw fur at all.
        let graphics = graphics.filter(|s| {
            use eframe::wgpu::{DeviceType, DownlevelFlags};
            let able = s.adapter.get_downlevel_capabilities().flags;
            s.adapter.get_info().device_type != DeviceType::Cpu
                && able.contains(DownlevelFlags::VERTEX_STORAGE)
        });
        if graphics.is_some() {
            remote.send(Command::Graphics);
        }
        Self {
            settings,
            remote,
            toy,
            graphics,
            fur: None,
            picture: None,
            texture: None,
            shown: 0,
            talk: Talk::Off,
            typed: String::new(),
            mark: None,
            marked: HashSet::new(),
            sheet: None,
            restart_asked: None,
            to_newest: false,
            runs: RunsPanel::default(),
            knowledge: KnowledgePanel::default(),
            models: ModelPanel::default(),
            enlarged: false,
        }
    }

    /// Brings the newest picture to the graphics chip, or draws it there.
    fn update_picture(&mut self, ctx: &egui::Context, view: &View, side: f32) {
        if view.pictures == self.shown {
            return;
        }
        self.shown = view.pictures;
        if let (Some(frame), Some(mesh), Some(state)) = (&view.fur, &view.fur_mesh, &self.graphics)
        {
            let size = (side * ctx.pixels_per_point()).round() as u32;
            self.texture = self
                .fur
                .get_or_insert_with(|| Fur::new(state, mesh))
                .draw(frame, size)
                .or(self.texture);
        } else if view.picture.width > 0 {
            let p = &view.picture;
            let image = ColorImage::from_rgba_unmultiplied([p.width, p.height], &p.rgba);
            match &mut self.picture {
                Some(t) => t.set(image, TextureOptions::LINEAR),
                None => self.picture = Some(ctx.load_texture("toy", image, TextureOptions::LINEAR)),
            }
            self.texture = self.picture.as_ref().map(TextureHandle::id);
        }
    }

    fn show_top(&mut self, ui: &mut Ui, view: &View) {
        let look = Look::of(ui);
        let wide = ui.available_width() >= 1000.0;
        Frame::new()
            .fill(look.surface)
            .inner_margin(Margin::symmetric(16, 8))
            .show(ui, |ui| {
                ui.horizontal(|ui| {
                    ui.set_min_height(44.0);
                    ui.label(bold(TITLE).size(16.0));
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        ui.spacing_mut().item_spacing.x = 4.0;
                        for (sheet, icon, label) in Sheet::ALL.iter().rev() {
                            if look::tool(ui, icon, label).clicked() {
                                self.sheet = Some(*sheet);
                                if *sheet == Sheet::Memory {
                                    self.remote.send(Command::Knowledge);
                                }
                            }
                        }
                        if wide {
                            ui.add_space(8.0);
                            ui.with_layout(Layout::left_to_right(Align::Center), |ui| {
                                ui.add_space(8.0);
                                self.show_lights(ui, view);
                            });
                        }
                    });
                });
                if !wide {
                    ui.horizontal(|ui| self.show_lights(ui, view));
                }
            });
        let rect = ui.min_rect();
        ui.painter()
            .hline(rect.x_range(), rect.bottom(), Stroke::new(1.0, look.line));
    }

    fn show_lights(&mut self, ui: &mut Ui, view: &View) {
        let lights = lights(view);
        ui.spacing_mut().item_spacing.x = 6.0;
        // The model's name needs more room than the rest.
        let share = |l: &Light| if l.label == "LLM" { 1.7 } else { 1.0 };
        let shares: f32 = lights.iter().map(share).sum();
        let unit = (ui.available_width() - 6.0 * (lights.len() - 1) as f32) / shares;
        for l in &lights {
            let r = look::light(
                ui,
                vec2(unit * share(l), 44.0),
                l.label,
                &l.value,
                l.level,
                l.meter,
            );
            let r = hints::on(r, l.label);
            Popup::from_toggle_button_response(&r)
                .width(320.0)
                .show(|ui| {
                    ui.set_max_width(320.0);
                    ui.label(bold(format!("{}: {}", l.label, l.value)));
                    ui.label(&l.about);
                    if l.label == "LLM" {
                        ui.horizontal(|ui| {
                            if ui.button("Check now").clicked() {
                                self.remote.send(Command::CheckModels);
                            }
                            let change = "Change model";
                            if view.models.is_some()
                                && hints::on(ui.button(change), change).clicked()
                            {
                                self.open_models(view);
                                ui.close();
                            }
                        });
                    }
                });
        }
    }

    fn show_toy(&mut self, ui: &mut Ui, view: &View, side: f32) {
        let look = Look::of(ui);
        self.update_picture(ui.ctx(), view, side);
        let (rect, response) = ui.allocate_exact_size(Vec2::splat(side), Sense::click_and_drag());
        response.widget_info(|| egui::WidgetInfo::labeled(egui::Role::Image, true, "The toy"));
        let radius = if side > 100.0 { 24.0 } else { 14.0 };
        ui.painter()
            .rect_filled(rect, radius, Color32::from_rgb(245, 232, 214));
        if let Some(texture) = self.texture {
            // The drawn face has the shape of the screen it is on.
            let screen = self
                .settings
                .companion()
                .is_none()
                .then(|| self.settings.screen());
            let size = screen.map_or(rect.size(), |s| {
                let size = vec2(s.width as f32, s.height as f32);
                size * side / size.max_elem()
            });
            let round = screen.is_some_and(|s| s.round);
            egui::Image::new((texture, size))
                .corner_radius(if round { side / 2.0 } else { radius })
                .paint_at(ui, Rect::from_center_size(rect.center(), size));
        }
        let edge = match view.status.mode.as_str() {
            "listening" => look.live,
            "thinking" => look.warn,
            "speaking" => look.accent,
            _ => Color32::TRANSPARENT,
        };
        ui.painter().rect_stroke(
            rect.expand(3.0),
            radius + 3.0,
            Stroke::new(3.0, edge),
            StrokeKind::Outside,
        );

        let corner = Rect::from_min_size(rect.right_top() + vec2(-46.0, 6.0), Vec2::splat(40.0));
        ui.scope_builder(UiBuilder::new().max_rect(corner), |ui| {
            ui.painter()
                .rect_filled(corner, 12.0, look.surface.gamma_multiply(0.8));
            let (icon, label) = if self.settings.folded {
                ("down", "Unfold the picture")
            } else {
                ("up", "Fold the picture")
            };
            if look::tool(ui, icon, label).clicked() {
                self.settings.folded = !self.settings.folded;
                self.send_settings();
            }
        });

        let corner = Rect::from_min_size(rect.left_top() + vec2(6.0, 6.0), Vec2::splat(40.0));
        ui.scope_builder(UiBuilder::new().max_rect(corner), |ui| {
            ui.painter()
                .rect_filled(corner, 12.0, look.surface.gamma_multiply(0.8));
            let (icon, label) = if self.enlarged {
                ("smaller", "Back to the talk")
            } else {
                ("larger", "Enlarge the picture")
            };
            if look::tool(ui, icon, label).clicked() {
                self.enlarged = !self.enlarged;
            }
        });

        if response.clicked()
            && let Some(at) = response.interact_pointer_pos()
        {
            self.remote.send(Command::Tap);
            let spot = (at - rect.min) / side;
            if self.settings.character == "trumbo" && (spot.x - 0.5).abs() > 0.17 && spot.y < 0.55 {
                let facing = self.settings.rotation.to_radians().cos().signum();
                self.remote
                    .send(Command::TouchEar(((spot.x - 0.5).signum() * facing) as i32));
            }
        }
        let turned = response.drag_delta().x;
        if response.dragged() && turned != 0.0 && self.settings.companion().is_some() {
            self.settings.rotation =
                (self.settings.rotation + turned / side * 280.0 + 180.0).rem_euclid(360.0) - 180.0;
            self.send_settings();
        }
    }

    fn send_settings(&self) {
        self.remote.send(Command::Settings(self.settings.clone()));
    }

    fn show_dock(&mut self, ui: &mut Ui, view: &View) {
        let one_row = ui.available_width() >= 560.0;
        let (width, gap) = (ui.available_width(), 8.0);
        ui.spacing_mut().item_spacing = Vec2::splat(gap);
        if one_row {
            let controls = (width * 0.52).min(4.0 * 92.0 + 3.0 * gap);
            ui.horizontal(|ui| {
                self.show_talk(ui, view, vec2(width - controls - gap, 68.0));
                self.show_controls(ui, view, vec2((controls - 3.0 * gap) / 4.0, 68.0));
            });
        } else {
            self.show_talk(ui, view, vec2(width, 60.0));
            ui.horizontal(|ui| self.show_controls(ui, view, vec2((width - 3.0 * gap) / 4.0, 48.0)));
        }
    }

    fn show_talk(&mut self, ui: &mut Ui, view: &View, size: Vec2) {
        let why = match view.mic {
            _ if view.status.muted => Some(("muted: unmute or type", "The microphone is off.")),
            MicState::Missing => Some((
                "no microphone: type instead",
                "This computer has no microphone.",
            )),
            MicState::NoRecognizer => Some((
                "type instead",
                "Speech recognition is not downloaded. Run toy/tools/get-stt.sh, then start this again.",
            )),
            _ => None,
        };
        let (title, more) = match (self.talk, why) {
            (_, Some((short, _))) => ("Hold to talk", short),
            (Talk::Held(_), _) => ("Listening", "let go when done"),
            (Talk::Latched(_), _) => ("Listening", "tap to stop"),
            _ => ("Hold to talk", "or tap to start · Space"),
        };
        let on = self.talk.is_on();
        let response = ui
            .add_enabled_ui(why.is_none(), |ui| look::talk(ui, size, title, more, on))
            .inner;
        let response = hints::on(response, "Hold to talk")
            .on_disabled_hover_text(why.map_or("", |(_, long)| long));
        // Space writes a space in a text field and presses a focused button.
        let free =
            self.sheet.is_none() && self.mark.is_none() && ui.memory(|m| m.focused().is_none());
        let space = free && ui.input(|i| i.key_down(Key::Space));
        let now = Instant::now();
        if why.is_some() {
            if on {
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
    }

    fn show_controls(&mut self, ui: &mut Ui, view: &View, size: Vec2) {
        let stop = look::control(ui, size, "stop", "Stop", false);
        if hints::on(stop, "Stop").clicked() {
            self.talk = Talk::Off;
            self.remote.send(Command::Stop);
        }
        let muted = view.status.muted;
        let (icon, label) = if muted {
            ("mic off", "Muted")
        } else {
            ("mic", "Mute")
        };
        let mute = look::control(ui, size, icon, label, muted);
        if hints::on(mute, "Mute").clicked() {
            self.remote.send(Command::Mute(!muted));
        }
        let sure = self.restart_asked.is_some_and(|t| t.elapsed() < SURE);
        let restart = look::control(
            ui,
            size,
            "restart",
            if sure { "Sure?" } else { "Restart" },
            sure,
        );
        if restart
            .on_hover_text("The toy forgets the child and starts again from hello. Press twice.")
            .clicked()
        {
            if sure {
                self.remote.send(Command::Restart);
            }
            self.restart_asked = (!sure).then(Instant::now);
        }
        let mark = look::control(ui, size, "flag", "Mark", false);
        if mark
            .on_hover_text("Write down what happened just now.")
            .clicked()
        {
            self.mark = Some(Mark {
                topic: "behaviour".into(),
                ..Mark::default()
            });
        }
    }

    fn show_conversation(&mut self, ui: &mut Ui, view: &View) {
        let look = Look::of(ui);
        ui.spacing_mut().item_spacing = vec2(6.0, 8.0);
        ui.horizontal(|ui| {
            let width = ui.available_width() - 48.0 - 6.0;
            let field = Frame::new()
                .fill(look.surface)
                .stroke(Stroke::new(1.0, look.line))
                .corner_radius(14)
                .inner_margin(Margin::symmetric(14, 0))
                .show(ui, |ui| {
                    ui.set_height(46.0);
                    ui.add_sized(
                        vec2(width - 30.0, 46.0),
                        TextEdit::singleline(&mut self.typed)
                            .frame(Frame::NONE)
                            .font(FontId::proportional(16.0))
                            .align(Align2::LEFT_CENTER)
                            .hint_text(RichText::new("Type what the child says").color(look.dim))
                            .char_limit(NOTE_MAX),
                    )
                })
                .inner;
            let (rect, send) = ui.allocate_exact_size(Vec2::splat(48.0), Sense::click());
            send.widget_info(|| egui::WidgetInfo::labeled(egui::Role::Button, true, "Say it"));
            ui.painter().rect_filled(rect, 14.0, look.accent);
            look::icon(ui.painter(), "send", rect.center(), 22.0, look.on_accent);
            let enter = field.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter));
            if enter || send.clicked() {
                let text = self.typed.trim();
                if !text.is_empty() {
                    self.remote.send(Command::Say(text.to_owned()));
                    self.to_newest = true;
                }
                self.typed.clear();
                field.request_focus();
            }
        });
        Frame::new()
            .fill(look.surface)
            .stroke(Stroke::new(1.0, look.line))
            .corner_radius(14)
            .show(ui, |ui| {
                let place = ui.available_rect_before_wrap();
                if view.lines.is_empty() {
                    ui.allocate_space(place.size());
                    let text = "Nothing said yet. Hold the button and talk, or type above.";
                    ui.painter().text(
                        place.center(),
                        Align2::CENTER_CENTER,
                        text,
                        FontId::proportional(15.0),
                        look.dim,
                    );
                    return;
                }
                let area = ScrollArea::vertical()
                    .auto_shrink(false)
                    .stick_to_bottom(true);
                let to_newest = std::mem::take(&mut self.to_newest);
                let out = area.show(ui, |ui| {
                    ui.spacing_mut().item_spacing.y = 0.0;
                    for line in view.lines.iter() {
                        self.show_line(ui, line);
                    }
                    if to_newest {
                        ui.scroll_to_cursor(Some(Align::BOTTOM));
                    }
                });
                if out.content_size.y - out.state.clamped_offset().y - out.inner_rect.height()
                    > 40.0
                {
                    let button = Rect::from_min_size(
                        place.right_bottom() - vec2(114.0, 48.0),
                        vec2(96.0, 36.0),
                    );
                    let text = RichText::new("Newest ↓").color(look.surface);
                    let pill = egui::Button::new(text).fill(look.ink).corner_radius(18);
                    self.to_newest = ui.put(button, pill).clicked();
                }
            });
    }

    fn show_line(&mut self, ui: &mut Ui, line: &Line) {
        let look = Look::of(ui);
        let marked = self.marked.contains(&line.n);
        let who = match line.who {
            Who::Toy => bold("Toy").color(look.accent),
            Who::Child => RichText::new("Child").color(look.dim),
            Who::Brain => RichText::new("Brain").color(look.dim),
        };
        let words = if line.who == Who::Brain {
            RichText::new(&line.text).size(13.0).color(look.dim)
        } else {
            RichText::new(&line.text)
        };
        let fill = if marked {
            look.warn.gamma_multiply(0.14)
        } else {
            Color32::TRANSPARENT
        };
        let row = Frame::new()
            .fill(fill)
            .inner_margin(Margin {
                left: 12,
                right: 4,
                top: 2,
                bottom: 2,
            })
            .show(ui, |ui| {
                let width = ui.available_width();
                let (who_width, flag_width) = (52.0, 36.0);
                ui.horizontal_top(|ui| {
                    ui.spacing_mut().item_spacing.x = 8.0;
                    let column = |ui: &mut Ui, width: f32, text: RichText| {
                        ui.allocate_ui_with_layout(
                            vec2(width, 0.0),
                            Layout::top_down(Align::Min),
                            |ui| {
                                ui.set_width(width);
                                ui.add_space(8.0);
                                ui.label(text);
                                ui.add_space(8.0);
                            },
                        );
                    };
                    column(ui, who_width, who.size(13.0));
                    column(ui, (width - who_width - flag_width - 16.0).max(60.0), words);
                    if look::flag(ui, marked).clicked() {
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
                });
            });
        let rect = row.response.rect;
        ui.painter().hline(
            rect.x_range(),
            rect.bottom(),
            Stroke::new(1.0, look.line.gamma_multiply(0.6)),
        );
    }

    /// The form of a mark. True: it is done.
    fn show_mark(&mut self, ui: &mut Ui) -> bool {
        let Some(mark) = &mut self.mark else {
            return true;
        };
        let look = Look::of(ui);
        let of_toy = mark.line.as_ref().is_some_and(|l| l.who == Who::Toy);
        let quote = mark
            .line
            .as_ref()
            .map_or("About this moment, not one line.", |l| &l.text);
        Frame::new()
            .fill(look.sunk)
            .corner_radius(12)
            .inner_margin(12)
            .show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.label(quote);
            });
        let chips = |ui: &mut Ui, title: &str, all: &[(&str, &str)], topic: &mut String| {
            ui.label(bold(title));
            ui.horizontal_wrapped(|ui| {
                ui.spacing_mut().item_spacing = Vec2::splat(6.0);
                for (id, label) in all {
                    if look::chip(ui, label, topic == id).clicked() {
                        *topic = (*id).to_owned();
                    }
                }
            });
        };
        if of_toy {
            chips(ui, "The toy learns from these", &REASONS, &mut mark.topic);
        }
        chips(ui, "For people", &TOPICS, &mut mark.topic);
        ui.label(bold("What happened"));
        let edge = Margin::symmetric(12, 10);
        let note = TextEdit::multiline(&mut mark.note)
            .desired_rows(4)
            .char_limit(NOTE_MAX)
            .margin(edge);
        ui.add(note.desired_width(f32::INFINITY));
        let learns = of_toy && REASONS.iter().any(|(id, _)| *id == mark.topic);
        if learns {
            ui.label(bold("What the toy should have said (optional)"));
            let better = TextEdit::singleline(&mut mark.better)
                .char_limit(NOTE_MAX)
                .margin(edge);
            ui.add(better.desired_width(f32::INFINITY));
        }
        ui.weak("Kept on this computer with the last lines of the talk.");
        let ready = learns || !mark.note.trim().is_empty();
        let save =
            look::primary(ui, "Save", ready).on_disabled_hover_text("Write what happened first.");
        if save.clicked() {
            let mark = std::mem::take(mark);
            self.marked.extend(mark.line.as_ref().map(|l| l.n));
            self.remote.send(Command::Mark(mark));
            return true;
        }
        false
    }

    fn show_settings(&mut self, ui: &mut Ui, view: &View) {
        let before = self.settings.clone();
        look::group(ui, "Voice and language", true, |ui| {
            let mut lang = if view.status.lang == "en" { "en" } else { "ru" }.to_owned();
            let was = lang.clone();
            look::pick(
                ui,
                "Language",
                &mut lang,
                &[("ru", "Русский"), ("en", "English")],
            );
            if lang != was {
                self.remote.send(Command::Lang(lang));
            }
            let voices = [
                ("Russian voice", "ru", &self.remote.voices_ru),
                ("English voice", "en", &self.remote.voices_en),
            ];
            for (title, code, names) in voices {
                let chosen = self.settings.voice_mut(code);
                // No choice, or a voice that is gone, means the first one.
                if !names.iter().any(|(id, _)| id == chosen)
                    && let Some((first, _)) = names.first()
                {
                    chosen.clone_from(first);
                }
                look::pick(ui, title, chosen, names);
            }
            slider(
                ui,
                "Pitch, semitones",
                Slider::new(&mut self.settings.pitch, PITCH),
            );
            self.show_favourites(ui, view);
        });
        look::group(ui, "Looks", true, |ui| {
            look::pick(ui, "Character", &mut self.settings.character, &CHARACTERS);
            if self.settings.companion().is_none() {
                look::pick(ui, "Face", &mut self.settings.face, &FACES);
                look::pick(
                    ui,
                    "Screen",
                    &mut self.settings.screen,
                    &SCREENS.map(|s| (s.id, s.name)),
                );
            } else {
                look::pick(ui, "Coat", &mut self.settings.material, &MATERIALS);
                let numbered = |names: &[&'static str]| {
                    (0i32..).zip(names.iter().copied()).collect::<Vec<_>>()
                };
                look::pick(
                    ui,
                    "Movement",
                    &mut self.settings.movement,
                    &numbered(&MOVEMENTS),
                );
                look::pick(
                    ui,
                    "Show as if",
                    &mut self.settings.preview,
                    &numbered(&PREVIEWS),
                );
                look::toggle(ui, "Detailed picture", &mut self.settings.detailed);
                look::toggle(ui, "Turn slowly", &mut self.settings.auto_rotate);
                let turned = Slider::new(&mut self.settings.rotation, -180.0..=180.0)
                    .suffix("°")
                    .fixed_decimals(0);
                slider(ui, "Turned by", turned);
            }
            if self.graphics.is_some() && self.settings.character == "trumbo" {
                look::pick(
                    ui,
                    "Draw with",
                    &mut self.settings.processor,
                    &[(false, "Graphics chip · soft fur"), (true, "Processor")],
                );
            }
            let drawn = if view.fur.is_some() {
                "Graphics chip"
            } else {
                "Processor"
            };
            look::field(ui, "Drawn by", |ui| ui.weak(drawn));
            look::toggle(ui, "Small moods of its own", &mut self.settings.lively);
        });
        if let Some(models) = &view.models {
            look::group(ui, "Language model", true, |ui| {
                let used = if models.choice.is_own() {
                    "My own server"
                } else {
                    "Default models"
                };
                look::field(ui, "In use", |ui| ui.weak(used));
                let change = "Change model";
                if hints::on(ui.button(change), change).clicked() {
                    self.open_models(view);
                }
            });
        }
        look::group(ui, "The child", true, |ui| {
            let mut band = view.details["profile"]["bandOverride"]
                .as_str()
                .unwrap_or_default()
                .to_owned();
            let was = band.clone();
            look::pick(ui, "Talk as for age", &mut band, &BANDS);
            if band != was {
                self.remote.send(Command::Band(band));
            }
            look::field(ui, "In use now", |ui| ui.weak(&view.status.band));
            if has_models(view) {
                look::toggle(ui, "Use the LLM", &mut self.settings.llm);
            }
        });
        look::group(ui, "The toy's body", false, |ui| self.show_body(ui));
        look::group(ui, "This window", true, |ui| {
            look::pick(ui, "Colours", &mut self.settings.theme, &THEMES);
            look::pick(
                ui,
                "Popup hints",
                &mut self.settings.hints,
                &hints::LANGUAGES,
            );
            look::field(ui, "Version", |ui| ui.weak(env!("CARGO_PKG_VERSION")));
        });
        if self.settings != before {
            if self.settings.theme != before.theme {
                dye(ui.ctx(), &self.settings.theme);
            }
            hints::choose(ui.ctx(), &self.settings.hints);
            self.send_settings();
        }
    }

    fn open_models(&mut self, view: &View) {
        if let Some(models) = &view.models {
            self.models.open(models);
            self.remote.send(Command::CheckUsual);
            self.sheet = Some(Sheet::Models);
        }
    }

    fn show_favourites(&mut self, ui: &mut Ui, view: &View) {
        let mut chosen = String::new();
        if !self.settings.favourites.is_empty() {
            let names: Vec<_> = std::iter::once((String::new(), "Choose…".to_owned()))
                .chain(
                    self.settings
                        .favourites
                        .iter()
                        .map(|f| (f.name.clone(), f.name.clone())),
                )
                .collect();
            look::pick(ui, "Favourite voices", &mut chosen, &names);
        }
        if let Some(f) = self.settings.favourites.iter().find(|f| f.name == chosen) {
            let f = f.clone();
            self.settings.voice_mut(&f.lang).clone_from(&f.voice);
            self.settings.pitch = f.pitch;
            self.send_settings();
            self.remote.send(Command::TryVoice);
        }
        ui.horizontal_wrapped(|ui| {
            if look::chip(ui, "Hear the voice", false).clicked() {
                self.send_settings();
                self.remote.send(Command::TryVoice);
            }
            if look::chip(ui, "Keep as a favourite", false).clicked() {
                let lang = if view.status.lang == "en" { "en" } else { "ru" };
                self.settings.keep_voice(lang, &view.voice);
            }
        });
    }

    fn show_body(&mut self, ui: &mut Ui) {
        let body = &mut self.settings.body;
        slider(
            ui,
            "Battery",
            Slider::new(&mut body.battery, 0..=100).suffix("%"),
        );
        look::toggle(ui, "Charging", &mut body.charging);
        slider(
            ui,
            "Temperature",
            Slider::new(&mut body.temperature, -10..=90).suffix("°"),
        );
        look::toggle(ui, "Camera shutter closed", &mut body.shutter);
        ui.horizontal_wrapped(|ui| {
            for (label, command) in [
                ("Shake the toy", Command::Shake),
                ("Long silent hold", Command::LongPress),
            ] {
                if look::chip(ui, label, false).clicked() {
                    self.remote.send(command);
                }
            }
        });
    }

    fn show_sheets(&mut self, ctx: &egui::Context, view: &View) {
        let screen = ctx.content_rect();
        if let Some(sheet) = self.sheet {
            let title = Sheet::ALL
                .iter()
                .find(|(s, ..)| *s == sheet)
                .map_or("Language model", |(_, _, title)| title);
            let width = if sheet == Sheet::Runs { 1240.0 } else { 460.0 };
            let open = side_sheet(ctx, screen, title, width, |ui| {
                match sheet {
                    Sheet::Settings => self.show_settings(ui, view),
                    Sheet::Memory => self.knowledge.show(ui, &self.remote, view),
                    Sheet::Runs => self.runs.show(ui, &self.remote, view),
                    Sheet::Help => show_help(ui),
                    Sheet::Models => {
                        let Some(models) = &view.models else {
                            return true;
                        };
                        let saved = self.models.show(ui, &self.remote, models);
                        if saved && !self.settings.llm {
                            self.settings.llm = true;
                            self.send_settings();
                        }
                        return saved;
                    }
                }
                false
            });
            if !open {
                self.sheet = None;
            }
        }
        if self.mark.is_some() && !side_sheet(ctx, screen, "Mark", 460.0, |ui| self.show_mark(ui)) {
            self.mark = None;
        }
    }
}

/// A sheet along the right edge over a dimmed window. False: close it.
fn side_sheet(
    ctx: &egui::Context,
    screen: Rect,
    title: &str,
    width: f32,
    body: impl FnOnce(&mut Ui) -> bool,
) -> bool {
    let id = Id::unique(("sheet", title));
    let width = width.min(screen.width());
    let area = Modal::default_area(id).anchor(Align2::RIGHT_TOP, Vec2::ZERO);
    let fill = ctx.global_style().visuals.window_fill;
    let modal = Modal::new(id)
        .area(area)
        .frame(Frame::new().fill(fill))
        .backdrop_color(Color32::from_rgba_unmultiplied(6, 24, 23, 115))
        .show(ctx, |ui| {
            ui.set_width(width);
            ui.set_height(screen.height());
            let mut close = false;
            let head = Frame::new()
                .inner_margin(Margin {
                    left: 20,
                    right: 12,
                    top: 8,
                    bottom: 8,
                })
                .show(ui, |ui| {
                    ui.horizontal(|ui| {
                        ui.label(bold(title).size(18.0));
                        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                            close = look::tool(ui, "close", "Close").clicked();
                        });
                    });
                });
            let head = head.response.rect;
            ui.painter().hline(
                head.left()..=head.left() + width,
                head.bottom(),
                Stroke::new(1.0, Look::of(ui).line),
            );
            ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                Frame::new()
                    .inner_margin(Margin::symmetric(20, 12))
                    .show(ui, |ui| {
                        ui.set_width(ui.available_width());
                        close |= body(ui);
                    });
            });
            close
        });
    !(modal.inner || modal.should_close())
}

fn dye(ctx: &egui::Context, theme: &str) {
    ctx.set_theme(match theme {
        "light" => ThemePreference::Light,
        "dark" => ThemePreference::Dark,
        _ => ThemePreference::System,
    });
}

fn slider(ui: &mut Ui, label: &str, slider: Slider<'_>) {
    look::field(ui, label, |ui| {
        ui.spacing_mut().slider_width = (ui.available_width() - 70.0).max(60.0);
        ui.add(slider);
    });
}

impl App {
    /// Draws the window's contents.
    pub(crate) fn show(&mut self, ui: &mut Ui) {
        let view = lock(&self.remote.view).clone();
        let ctx = ui.ctx().clone();
        let look = Look::of(ui);
        if self.enlarged && self.sheet.is_none() && ctx.input(|i| i.key_pressed(Key::Escape)) {
            self.enlarged = false;
        }
        CentralPanel::default().frame(Frame::new().fill(look.bg)).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 0.0;
            ui.scope(|ui| self.show_top(ui, &view));
            if let Some(why) = &view.fatal {
                Frame::new().fill(look.live).inner_margin(Margin::symmetric(16, 10)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    let text = format!("The toy stopped: {why}. What it remembered is saved: close the window and start again.");
                    ui.label(RichText::new(text).color(look.on_live));
                });
            }
            let main = ui.available_rect_before_wrap().shrink2(vec2(PAD, 12.0));
            let small = main.width() < 1000.0;
            let dock = if small { 116.0 } else { 68.0 };
            let caption = 64.0;
            // The toy and its buttons, then the chat with what is left.
            let largest = (main.height() - dock - caption - 34.0).max(120.0);
            let left = if self.enlarged { main.width() } else if small { main.width() * 0.5 } else { largest.clamp(560.0, main.width() - 400.0).min(900.0) };
            let side = if self.settings.folded && !self.enlarged { 200.0f32.min(largest) } else { largest.min(left - 12.0) };
            let (toy, chat) = main.split_left_right_at_x(main.left() + left);
            let (toy, buttons) = toy.split_top_bottom_at_y(toy.bottom() - dock);

            let top = toy.top() + ((toy.height() - side - caption - 20.0) / 2.0).max(6.0);
            let stage = Rect::from_min_size(pos2(toy.center().x - side / 2.0, top), Vec2::splat(side));
            ui.scope_builder(UiBuilder::new().max_rect(stage), |ui| self.show_toy(ui, &view, side));
            let words = Rect::from_min_size(pos2(toy.left(), stage.bottom() + 12.0), vec2(toy.width(), caption));
            ui.scope_builder(UiBuilder::new().max_rect(words), |ui| {
                ScrollArea::vertical().id_salt("caption").auto_shrink(false).show(ui, |ui| {
                    ui.vertical_centered(|ui| {
                        ui.set_max_width(ui.available_width().min(640.0));
                        ui.label(RichText::new(&view.caption).size(16.0).variation(b"wght", 600.0));
                    });
                });
            });
            ui.scope_builder(UiBuilder::new().max_rect(buttons), |ui| self.show_dock(ui, &view));
            if !self.enlarged {
                let chat = Rect::from_min_max(chat.min + vec2(PAD, 0.0), chat.max);
                ui.scope_builder(UiBuilder::new().max_rect(chat), |ui| self.show_conversation(ui, &view));
            }
        });
        self.show_sheets(&ctx, &view);
        if let Some((text, _)) = view.toast.as_ref().filter(|(_, at)| at.elapsed() < TOAST) {
            let area = egui::Area::new(Id::unique("toast"))
                .order(egui::Order::Tooltip)
                .interactable(false);
            // Beside an open sheet, not over it.
            let sheet = self.sheet.is_some() && self.sheet != Some(Sheet::Runs);
            let aside = if sheet && ctx.content_rect().width() >= 1000.0 {
                -230.0
            } else {
                0.0
            };
            area.anchor(Align2::CENTER_BOTTOM, vec2(aside, -110.0))
                .show(&ctx, |ui| {
                    Frame::new()
                        .fill(look.ink)
                        .corner_radius(12)
                        .inner_margin(Margin::symmetric(16, 10))
                        .show(ui, |ui| {
                            ui.label(RichText::new(text).color(look.surface));
                        });
                });
        }
        ctx.request_repaint_after(Duration::from_millis(500));
    }

    /// The window is closing: the toy saves what it knows.
    pub(crate) fn end(&mut self) {
        self.remote.send(Command::Quit);
        if let Some(toy) = self.toy.take() {
            // It ends within a tick; it already told the window if it broke.
            let _ = toy.join();
        }
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut Ui, _frame: &mut eframe::Frame) {
        self.show(ui);
    }

    fn on_exit(&mut self) {
        self.end();
    }
}

fn capital(word: &str) -> String {
    let mut letters = word.chars();
    letters
        .next()
        .map_or_else(String::new, |c| c.to_uppercase().chain(letters).collect())
}

fn lights(view: &View) -> [Light; 6] {
    let light = |label, value: &str, level, about: &str| Light {
        label,
        value: capital(value),
        level,
        about: about.to_owned(),
        meter: None,
    };
    let (mode, level) = match view.status.mode.as_str() {
        "listening" => ("Listening", Level::Active),
        "thinking" => ("Thinking", Level::Ok),
        "speaking" => ("Speaking", Level::Ok),
        "resting" => ("Resting", Level::Warn),
        _ => ("Waiting", Level::Ok),
    };
    let mood = match view.status.mood.as_str() {
        "" | "neutral" => "Calm",
        mood => mood,
    };
    let (model, model_level, models) = model_light(view);
    let (mic, mic_level) = match view.mic {
        _ if view.status.muted => ("Muted", Level::Warn),
        MicState::Ready => ("Ready", Level::Ok),
        MicState::Open => ("On", Level::Active),
        MicState::Missing => ("None, type", Level::Warn),
        MicState::NoRecognizer => ("Type instead", Level::Warn),
        MicState::Problem => ("Problem", Level::Bad),
    };
    let mic_about = match view.mic {
        _ if !view.mic_problem.is_empty() => &view.mic_problem,
        MicState::NoRecognizer => "Speech recognition is not downloaded. Run toy/tools/get-stt.sh.",
        _ => "It opens when you talk and closes soon after.",
    };
    let (voice_level, voice_about) = if view.voice_problem.is_empty() {
        (Level::Ok, "Which voice speaks for the toy.")
    } else {
        (Level::Warn, view.voice_problem.as_str())
    };
    let voice = if view.status.mode == "speaking" {
        format!("▶ {}", view.voice)
    } else {
        view.voice.clone()
    };
    let memory = if view.storage_problem.is_empty() {
        light(
            "Memory",
            "Saved",
            Level::Ok,
            "What the toy learned is on this computer.",
        )
    } else {
        light("Memory", "Not saved", Level::Bad, &view.storage_problem)
    };
    [
        light("Toy", mode, level, "What the toy is doing."),
        light("Mood", mood, Level::Ok, "The mood on the toy's face."),
        light("LLM", &model, model_level, &models),
        Light {
            meter: (view.mic == MicState::Open).then(|| view.level.sqrt()),
            ..light("Microphone", mic, mic_level, mic_about)
        },
        light("Voice", &voice, voice_level, voice_about),
        memory,
    ]
}

/// The model that answers now, its colour, and the state of all of them.
/// There is a language model the toy could ask.
fn has_models(view: &View) -> bool {
    view.health["providers"]
        .as_array()
        .is_some_and(|p| !p.is_empty())
}

fn model_light(view: &View) -> (String, Level, String) {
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
        details.join("\n")
    };
    if list.is_empty() {
        return ("script only".into(), Level::Warn, details);
    }
    if view.llm_off {
        return ("off, script only".into(), Level::Warn, details);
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
                Level::Ok,
                details,
            )
        }
        None if view.health["state"] == "unchecked" => ("checking…".into(), Level::Idle, details),
        None => ("not answering, script only".into(), Level::Warn, details),
    }
}

fn show_help(ui: &mut Ui) {
    for (title, text) in [
        (
            "Talk",
            "Hold the button or Space, speak, let go. Or tap to start and tap again to finish.",
        ),
        (
            "Type",
            "The box above the conversation says what the child would say. It works while muted, too.",
        ),
        (
            "Hints",
            "Point at a control or its name to read what it does. Settings, This window, has them in Russian, too.",
        ),
        (
            "Memory and marks",
            "What the toy knows, as a file you can save, load and bring back, and the marks it learns from.",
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
            "Language model",
            "Settings or the LLM light, Change model: which model is asked first, or a server of your own.",
        ),
        (
            "Privacy",
            "Sound, recognition, the voice and everything the toy remembers stay on this computer. \
             Only text goes to a model: an online one if you set up a key for it, or the server you choose.",
        ),
    ] {
        look::group(ui, title, true, |ui| {
            ui.weak(text);
        });
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    use crate::models::Choice;
    use crate::net::Net;
    use crate::secrets::Secrets;
    use crate::session::{Offer, Options, Switch};
    use egui_kittest::Harness;
    use egui_kittest::kittest::Queryable as _;

    /// The real window over a real toy, without a screen, sound or models.
    fn window(data: &std::path::Path, size: Vec2) -> Harness<'static, App> {
        window_with(data, size, Net::new(Secrets::default(), None))
    }

    fn window_with(data: &std::path::Path, size: Vec2, net: Net) -> Harness<'static, App> {
        let options = Options {
            data: data.to_owned(),
            models: None,
            switch: Switch::Saved,
            local_model: String::new(),
            silent: true,
            seed: Some(1),
        };
        let (session, remote) = Session::start(options, net).unwrap();
        let toy = std::thread::spawn(move || session.run(|| ()));
        let h = Harness::builder()
            .with_size(size)
            .with_max_steps(8)
            .wgpu()
            .build_eframe(|cc| {
                cc.egui_ctx.add_font_provider(std::sync::Arc::new(
                    egui_system_font_provider::SystemFontProvider::new(),
                ));
                App::new(
                    &cc.egui_ctx,
                    cc.wgpu_render_state.clone(),
                    remote,
                    Some(toy),
                )
            });
        if cfg!(target_os = "macos") {
            assert!(h.state().graphics.is_some(), "every Mac has a chip");
        }
        h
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
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        dye(&h.ctx, "light");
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
        assert_eq!(
            view(&h).fur.is_some(),
            h.state().graphics.is_some(),
            "the graphics chip draws Trumbo, if there is one"
        );
        h.run_steps(3);
        picture(&mut h, "talk");

        h.get_all_by_label("Mark this line").last().unwrap().click();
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

    /// Brings a button of a sheet into sight and clicks it.
    fn press(h: &mut Harness<'_, App>, label: &str) {
        h.get_by_label(label).scroll_to_me();
        h.run_steps(30);
        h.get_by_label(label).click();
        h.run_steps(3);
    }

    /// Says it as the child, and waits until the toy has answered.
    fn say(h: &mut Harness<'_, App>, words: &str) {
        let before = view(h).lines.len();
        h.state().remote.send(Command::Say(words.into()));
        wait(h, "the answer", |h| {
            let v = view(h);
            v.status.mode == "idle"
                && v.lines[before.min(v.lines.len())..]
                    .iter()
                    .any(|l| l.who == Who::Toy)
        });
    }

    fn change(h: &mut Harness<'_, App>, f: impl FnOnce(&mut Settings)) {
        let app = h.state_mut();
        f(&mut app.settings);
        app.send_settings();
    }

    #[test]
    fn the_toy_can_be_saved_forgotten_and_brought_back() {
        let dir = tempfile::tempdir().unwrap();
        let file = dir.path().join("saved.json");
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        dye(&h.ctx, "light");
        wait(&mut h, "the greeting", |h| {
            view(h).status.mode == "idle" && view(h).lines.len() > 1
        });
        say(&mut h, "Меня зовут Маша");
        say(&mut h, "да");
        wait(&mut h, "the name", |h| view(h).status.child == "Маша");
        let marked = view(&h)
            .lines
            .iter()
            .rev()
            .find(|l| l.who == Who::Toy)
            .cloned();
        h.state().remote.send(Command::Mark(Mark {
            line: marked,
            topic: "too_hard".into(),
            ..Mark::default()
        }));

        h.get_by_label("Memory and marks").click();
        wait(&mut h, "the mark", |h| view(h).knowledge.notes.len() == 1);
        h.run_steps(3);
        picture(&mut h, "knowledge");
        press(&mut h, "Switch off");
        wait(&mut h, "the mark is off", |h| {
            !view(h).knowledge.notes[0].active
        });
        h.state().remote.send(Command::SaveToy(file.clone()));
        wait(&mut h, "the file", |h| {
            view(h).toast.is_some() && file.exists()
        });

        press(&mut h, "Start over…");
        wait(&mut h, "the question", |h| {
            view(h).knowledge.offered.is_some()
        });
        assert_eq!(
            view(&h).status.child,
            "Маша",
            "nothing happens before the yes"
        );
        h.run_steps(3);
        picture(&mut h, "start over");
        press(&mut h, "Forget everything and start over");
        wait(&mut h, "a new start", |h| view(h).status.child.is_empty());

        h.state()
            .remote
            .send(Command::Offer(Offer::Load(file.clone())));
        wait(&mut h, "what is in the file", |h| {
            view(h).knowledge.offered.is_some()
        });
        h.run_steps(3);
        picture(&mut h, "load");
        press(&mut h, "Replace the toy's memory");
        wait(&mut h, "the loaded toy", |h| {
            view(h).status.child == "Маша" && view(h).knowledge.notes.len() == 1
        });
        h.run_steps(3);
        press(&mut h, "Delete");
        h.run_steps(3);
        press(&mut h, "Sure? Delete");
        wait(&mut h, "no marks", |h| view(h).knowledge.notes.is_empty());

        std::fs::write(&file, "{}").unwrap();
        h.state().remote.send(Command::Offer(Offer::Load(file)));
        h.run_steps(20);
        std::thread::sleep(Duration::from_millis(200));
        assert!(view(&h).knowledge.offered.is_none(), "not a saved toy");
        assert_eq!(view(&h).status.child, "Маша");
        eframe::App::on_exit(h.state_mut());
    }

    #[test]
    fn the_drawn_face_changes_its_style_and_its_screen() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        for (face, screen, size) in [
            ("classic", "st7789", (240, 320)),
            ("eye", "gc9a01", (240, 240)),
            ("plush", "pi-hdmi", (480, 320)),
        ] {
            change(&mut h, |s| {
                (s.character, s.face, s.screen) = ("plush".into(), face.into(), screen.into());
            });
            wait(&mut h, face, |h| {
                (view(h).picture.width, view(h).picture.height) == size
            });
            h.run_steps(10);
            picture(&mut h, face);
        }
        h.get_by_label("Settings").click();
        h.run_steps(5);
        press(&mut h, "The toy's body");
        h.get_by_label("Long silent hold").scroll_to_me();
        h.run_steps(30);
        change(&mut h, |s| s.hints = "ru".into());
        hints::choose(&h.ctx, "ru");
        h.get_by_label("Shake the toy").hover();
        for _ in 0..30 {
            h.step();
            std::thread::sleep(Duration::from_millis(30));
        }
        assert!(h.query_by_label_contains("ребёнок её потряс").is_some());
        picture(&mut h, "body");
        h.key_press(Key::Escape);
        h.run_steps(3);
        h.get_by_label("Enlarge the picture").click();
        h.run_steps(3);
        assert!(h.query_by_role(egui::accesskit::Role::TextInput).is_none());
        picture(&mut h, "enlarged");
        h.key_press(Key::Escape);
        h.run_steps(3);
        assert!(h.query_by_role(egui::accesskit::Role::TextInput).is_some());
        eframe::App::on_exit(h.state_mut());
    }

    /// A model server that knows `small-model` and gives useless answers.
    /// Everybody who does not send this key is refused.
    fn model_server(key: Option<&'static str>) -> String {
        use std::io::{Read as _, Write as _};

        let server = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        let at = server.local_addr().unwrap().to_string();
        std::thread::spawn(move || {
            for stream in server.incoming() {
                let mut stream = stream.unwrap();
                let (mut asked, mut part) = (Vec::new(), [0; 65536]);
                loop {
                    let n = stream.read(&mut part).unwrap_or(0);
                    asked.extend_from_slice(&part[..n]);
                    let text = String::from_utf8_lossy(&asked).to_lowercase();
                    let length = text
                        .split("content-length: ")
                        .nth(1)
                        .and_then(|t| t.lines().next()?.trim().parse().ok())
                        .unwrap_or(0);
                    let head = asked.windows(4).position(|w| w == b"\r\n\r\n");
                    if n == 0 || head.is_some_and(|h| asked.len() >= h + 4 + length) {
                        break;
                    }
                }
                let known = key.is_none_or(|k| {
                    String::from_utf8_lossy(&asked).contains(&format!("Bearer {k}"))
                });
                let (status, body) = if known {
                    (
                        "200 OK",
                        r#"{"data":[{"id":"small-model"}],"choices":[{"message":{"content":"{}"}}]}"#,
                    )
                } else {
                    ("401 No", "")
                };
                let _ = write!(
                    stream,
                    "HTTP/1.1 {status}\r\ncontent-length: {}\r\nconnection: close\r\n\r\n{body}",
                    body.len()
                );
            }
        });
        at
    }

    #[test]
    fn a_default_model_can_be_asked_first() {
        let (first, second) = (model_server(None), model_server(None));
        let net = Net::new(Secrets::default(), Some(format!("http://{first}")))
            .with_ollama(Some(&format!("http://{second}")));
        let dir = tempfile::tempdir().unwrap();
        let mut h = window_with(dir.path(), Vec2::new(1200.0, 900.0), net);
        dye(&h.ctx, "light");
        let ready = |v: &View, n: usize, name: &str| {
            let usual = &v.models.as_ref().unwrap().usual["providers"][n];
            usual["name"] == name && usual["state"] == "ready"
        };
        wait(&mut h, "both servers", |h| {
            let v = view(h);
            v.models.is_some() && ready(&v, 0, "llamacpp") && ready(&v, 1, "ollama")
        });
        h.get_by_label("LLM").click();
        h.run_steps(5);
        h.get_by_label("Change model").click();
        h.run_steps(5);
        assert_eq!(h.state().sheet, Some(Sheet::Models));
        h.get_by_label_contains("Ask first: ollama").click();
        h.run_steps(5);
        picture(&mut h, "default models");
        press(&mut h, "Save the choice");
        wait(&mut h, "Ollama first", |h| ready(&view(h), 0, "ollama"));
        assert_eq!(view(&h).models.unwrap().choice.first, "ollama");
    }

    #[test]
    fn an_own_model_server_is_tested_saved_and_left_again() {
        use egui::accesskit::Role::{PasswordInput, TextInput};

        let at = model_server(Some("secret-1"));
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 900.0));
        dye(&h.ctx, "light");
        wait(&mut h, "the models", |h| view(h).models.is_some());
        h.get_by_label("Settings").click();
        h.run_steps(5);
        press(&mut h, "Change model");
        h.run_steps(5);
        press(&mut h, "My own server");
        press(&mut h, "Test");
        h.get_by_label("Type the server's address, for example 192.168.1.20:11434.");

        let fill = |h: &mut Harness<'_, App>, role, label: &str, words: &str| {
            h.get_by_role_and_label(role, label).focus();
            h.run_steps(2);
            h.get_by_role_and_label(role, label).type_text(words);
            h.run_steps(2);
        };
        let key = "API key (only if your server needs one)";
        fill(&mut h, TextInput, "Address", &format!("{at}/v1"));
        press(&mut h, "Test");
        let refused = "The server refused (HTTP 401). Check the API key.";
        wait(&mut h, "the refusal", |h| {
            h.query_by_label(refused).is_some()
        });
        fill(&mut h, PasswordInput, key, "secret-1");
        press(&mut h, "Test");
        let works = "The server works: 1 model.";
        wait(&mut h, "the model list", |h| {
            h.query_by_label(works).is_some()
        });
        press(&mut h, "small-model");
        picture(&mut h, "own model server");
        press(&mut h, "Save the choice");
        assert_eq!(h.state().sheet, None);
        wait(&mut h, "the own server", |h| {
            let v = view(h);
            v.health["providers"][0]["name"] == "my server"
                && v.health["providers"][0]["state"] == "ready"
        });

        // The window never gets the key back, and the file is its owner's only.
        let models = view(&h).models.unwrap();
        assert!(models.has_key && models.choice.key.is_empty());
        assert_eq!(models.choice.model, "small-model");
        let file = dir.path().join("llm.json");
        let saved = std::fs::read_to_string(&file).unwrap();
        assert!(saved.contains("secret-1"));
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt as _;
            let mode = std::fs::metadata(&file).unwrap().permissions().mode();
            assert_eq!(mode & 0o777, 0o600);
        }

        // Back to the default models: the server and its key stay for next time.
        h.get_by_label("Settings").click();
        h.run_steps(5);
        press(&mut h, "Change model");
        press(&mut h, "Default models");
        press(&mut h, "Save the choice");
        wait(&mut h, "no server", |h| {
            !view(h).models.unwrap().choice.is_own() && !has_models(&view(h))
        });
        let saved = Choice::parse(Some(&std::fs::read_to_string(&file).unwrap()));
        assert_eq!(
            (saved.key.as_str(), saved.base),
            ("secret-1", format!("http://{at}"))
        );
    }

    #[test]
    fn the_processor_can_draw_and_a_favourite_voice_comes_back() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        wait(&mut h, "a picture", |h| {
            view(h).fur.is_some() || !view(h).picture.rgba.is_empty()
        });
        // Without a graphics chip there is no choice.
        if h.state().graphics.is_some() {
            wait(&mut h, "the fur", |h| view(h).fur.is_some());
            change(&mut h, |s| s.processor = true);
            wait(&mut h, "the processor's picture", |h| {
                view(h).fur.is_none() && !view(h).picture.rgba.is_empty()
            });
            change(&mut h, |s| s.processor = false);
            wait(&mut h, "the fur again", |h| view(h).fur.is_some());
        }

        h.get_by_label("Settings").click();
        h.run_steps(5);
        change(&mut h, |s| s.pitch = 7);
        h.get_by_label("Keep as a favourite").click();
        h.run_steps(5);
        let kept = h.state().settings.favourites[0].clone();
        assert_eq!(kept.pitch, 7);
        change(&mut h, |s| s.pitch = 0);
        h.run_steps(5);
        h.get_by_value("Choose…").click();
        h.run_steps(5);
        h.get_by_label(&kept.name).click();
        h.run_steps(5);
        assert_eq!(h.state().settings.pitch, 7);
        eframe::App::on_exit(h.state_mut());

        // It is there the next time, too.
        let again = window(dir.path(), Vec2::new(1200.0, 800.0));
        assert_eq!(again.state().settings.favourites, [kept]);
    }

    #[test]
    fn an_empty_battery_sends_the_toy_to_rest_and_the_charger_wakes_it() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        wait(&mut h, "the greeting", |h| {
            view(h).status.mode == "idle" && view(h).lines.len() > 1
        });
        change(&mut h, |s| s.body.battery = 2);
        wait(&mut h, "rest", |h| view(h).status.mode == "resting");
        change(&mut h, |s| s.body.charging = true);
        wait(&mut h, "awake", |h| view(h).status.mode == "idle");
        wait(&mut h, "the charger", |h| {
            view(h).details["toy"]["power"]["charging"] == true
        });
        change(&mut h, |s| s.body.shutter = true);
        h.state().remote.send(Command::Shake);
        h.state().remote.send(Command::LongPress);
        h.get_by_label("Settings").click();
        h.run_steps(10);
        assert!(view(&h).fatal.is_none());
        eframe::App::on_exit(h.state_mut());
    }

    #[test]
    fn choices_are_saved_when_the_window_closes() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        h.get_by_label("Settings").click();
        h.run_steps(3);
        h.get_by_role_and_label(egui::accesskit::Role::CheckBox, "Turn slowly")
            .click();
        h.run_steps(3);
        picture(&mut h, "settings");
        h.get_by_label("Close").click();
        h.run_steps(3);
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
            ("Memory and marks", Sheet::Memory),
            ("Conversations", Sheet::Runs),
            ("Help", Sheet::Help),
        ] {
            h.get_all_by_label(name).next().unwrap().click();
            h.run_steps(4);
            assert_eq!(h.state().sheet, Some(sheet));
            picture(&mut h, &name.to_lowercase());
            h.get_by_label("Close").click();
            h.run_steps(3);
            assert_eq!(h.state().sheet, None);
        }
        eframe::App::on_exit(h.state_mut());
    }

    #[test]
    fn the_picture_changes_with_the_character_and_the_coat() {
        let dir = tempfile::tempdir().unwrap();
        let mut h = window(dir.path(), Vec2::new(1200.0, 800.0));
        let chip = h.state().graphics.is_some();
        wait(&mut h, "the coat", |h| {
            view(h).pictures > 3 && view(h).fur.is_some() == chip
        });
        for (character, material, name) in [
            ("trumbo", 2, "skin"),
            ("plush", 0, "face"),
            ("piko", 0, "piko"),
        ] {
            let app = h.state_mut();
            app.settings.character = character.into();
            app.settings.material = material;
            app.send_settings();
            let before = view(&h).pictures;
            wait(&mut h, name, |h| {
                view(h).fur.is_none() && view(h).pictures > before + 3
            });
            h.run_steps(2);
            picture(&mut h, name);
        }
        for (material, name) in [(0, "plush coat"), (4, "velvet"), (6, "short fur")] {
            let app = h.state_mut();
            app.settings.character = "trumbo".into();
            app.settings.material = material;
            app.send_settings();
            let before = view(&h).pictures;
            wait(&mut h, name, |h| match &view(h).fur {
                Some(fur) => fur.material == material,
                None => !chip && view(h).pictures > before + 3,
            });
            h.run_steps(2);
            picture(&mut h, name);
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
