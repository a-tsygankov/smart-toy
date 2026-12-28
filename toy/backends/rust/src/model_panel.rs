//! The "Language model" sheet: the usual models or a grown-up's own server
//! (`web/public/own-llm-panel.js`).

use eframe::egui::{Margin, TextEdit, Ui, WidgetText};
use serde_json::Value;

use crate::hints;
use crate::look::{self, Look, bold};
use crate::models::{Choice, Source, answers_now, describe, parse_address};
use crate::session::{Command, Models, Remote};

/// What is in the boxes until it is saved.
#[derive(Default)]
pub struct ModelPanel {
    source: Source,
    address: String,
    model: String,
    key: String,
    /// Use the saved key, which this window never sees.
    keep_key: bool,
    /// The address the saved key belongs to.
    saved_base: String,
    first: String,
    /// The number of the last test, and whether it was asked by this opening.
    test: u32,
    tested: bool,
    problem: &'static str,
}

fn radio(ui: &mut Ui, on: bool, label: &str, hint: &str) -> bool {
    let text: WidgetText = label.into();
    hints::on(ui.radio(on, text), hint).clicked()
}

fn text_box(ui: &mut Ui, label: &str, hint: &str, edit: TextEdit<'_>) {
    let name = hints::on(ui.label(label), hint);
    let edit = edit
        .margin(Margin::symmetric(12, 10))
        .desired_width(f32::INFINITY);
    ui.add(edit).labelled_by(name.id);
    ui.add_space(6.0);
}

impl ModelPanel {
    /// Fills the boxes with what is in use.
    pub fn open(&mut self, models: &Models) {
        let c = &models.choice;
        *self = Self {
            source: c.source,
            address: c.base.clone(),
            model: c.model.clone(),
            key: String::new(),
            keep_key: models.has_key,
            saved_base: c.base.clone(),
            first: c.first.clone(),
            test: self.test,
            tested: false,
            problem: "",
        };
    }

    /// What is in the boxes, or nothing after saying what is wrong.
    fn read(&mut self) -> Option<Choice> {
        let own = self.source == Source::Own;
        let base = match parse_address(&self.address) {
            Ok(base) => base,
            Err(problem) if own => {
                self.problem = problem;
                return None;
            }
            // Back to the usual models: the server saved before stays.
            Err(_) => self.saved_base.clone(),
        };
        self.problem = "";
        Some(Choice {
            source: self.source,
            base,
            model: self.model.trim().to_owned(),
            key: self.key.trim().to_owned(),
            first: self.first.clone(),
        })
    }

    /// True: saved, close the sheet.
    pub fn show(&mut self, ui: &mut Ui, remote: &Remote, models: &Models) -> bool {
        if radio(
            ui,
            self.source == Source::Online,
            "Default models",
            "Default models",
        ) {
            self.source = Source::Online;
            self.problem = "";
        }
        ui.indent("usual", |ui| self.show_usual(ui, &models.usual));
        ui.add_space(8.0);
        if radio(
            ui,
            self.source == Source::Own,
            "My own server",
            "My own server",
        ) {
            self.source = Source::Own;
        }
        if self.source == Source::Own {
            ui.indent("own", |ui| self.show_own(ui, remote, models));
        }
        if !self.problem.is_empty() {
            ui.colored_label(Look::of(ui).live, self.problem);
        }
        ui.add_space(12.0);
        if look::primary(ui, "Save the choice", true).clicked()
            && let Some(choice) = self.read()
        {
            remote.send(Command::UseModel {
                choice,
                keep_key: self.keep_key,
            });
            return true;
        }
        false
    }

    fn show_usual(&mut self, ui: &mut Ui, health: &Value) {
        ui.weak("Tried in this order; the first that answers is used.");
        let now = answers_now(health);
        if !now.is_empty() {
            ui.label(bold(now));
        }
        let list = health["providers"]
            .as_array()
            .map_or(&[][..], Vec::as_slice);
        match list {
            [] => {
                ui.label("None is set up, so the toy would follow its own script.");
            }
            [one] => {
                ui.label(describe(one));
            }
            all => {
                let name = |p: &Value| p["name"].as_str().unwrap_or_default().to_owned();
                if !all.iter().any(|p| name(p) == self.first) {
                    self.first.clear();
                }
                let automatic = "Automatic: the usual order";
                if radio(ui, self.first.is_empty(), automatic, automatic) {
                    self.first.clear();
                    self.source = Source::Online;
                }
                for p in all {
                    let chosen = name(p) == self.first;
                    ui.add_enabled_ui(chosen || p["state"] == "ready", |ui| {
                        let label = format!("Ask first: {}", describe(p));
                        if radio(ui, chosen, &label, "Ask first") {
                            self.first = name(p);
                            self.source = Source::Online;
                        }
                    });
                }
            }
        }
    }

    fn show_own(&mut self, ui: &mut Ui, remote: &Remote, models: &Models) {
        let look = Look::of(ui);
        text_box(
            ui,
            "Address",
            "Address",
            TextEdit::singleline(&mut self.address).hint_text("http://192.168.1.20:11434"),
        );
        text_box(
            ui,
            "Model (empty: the toy picks one)",
            "Model name",
            TextEdit::singleline(&mut self.model),
        );
        let kept = if !self.keep_key {
            ""
        } else if parse_address(&self.address).is_ok_and(|b| b == self.saved_base) {
            "Saved. Type to replace it"
        } else {
            "The saved key is for the other address"
        };
        text_box(
            ui,
            "API key (only if your server needs one)",
            "API key",
            TextEdit::singleline(&mut self.key)
                .password(true)
                .hint_text(kept),
        );
        ui.horizontal(|ui| {
            let waiting = self.tested && models.testing == self.test;
            let test = ui.add_enabled(!waiting, eframe::egui::Button::new("Test"));
            if hints::on(test, "Test").clicked()
                && let Some(choice) = self.read()
            {
                self.test = self.test.wrapping_add(1);
                self.tested = true;
                remote.send(Command::TestModel {
                    number: self.test,
                    choice,
                    keep_key: self.keep_key,
                });
            }
            if self.keep_key {
                let forget = "Forget the saved key";
                if hints::on(ui.button(forget), forget).clicked() {
                    self.keep_key = false;
                }
            }
        });
        if self.tested {
            match &models.tested {
                Some((number, t)) if *number == self.test => {
                    ui.colored_label(if t.ok { look.ok } else { look.live }, &t.message);
                    for id in &t.models {
                        if look::chip(ui, id, *id == self.model).clicked() {
                            self.model.clone_from(id);
                        }
                    }
                }
                _ => {
                    ui.label("Asking your server…");
                }
            }
        }
        ui.add_space(6.0);
        ui.weak(
            "For any server with the OpenAI-style API: Ollama, LM Studio, llama.cpp, vLLM. The address \
             and key are kept on this computer, in the simulator's folder. If your server does not answer, \
             the toy uses its own script, not the default models. When you mark a line, the last model \
             answers are saved with it.",
        );
    }
}
