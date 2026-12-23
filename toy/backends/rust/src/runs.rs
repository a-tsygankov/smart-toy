//! Written conversations played to language models (ADR 0014,
//! `docs/protocols/scenario-run-v1.md`).

use std::collections::BTreeSet;

use eframe::egui::{Button, CollapsingHeader, Color32, RichText, ScrollArea, Slider, Ui};
use serde_json::{Value, json};

use crate::session::{Command, Remote, View};

/// The conversations both other simulators use.
static SCENARIOS: &str = include_str!("../../../../web/public/scenarios.json");

/// Choices of the panel.
pub struct RunsPanel {
    file: Value,
    scenarios: BTreeSet<String>,
    models: BTreeSet<(String, String)>,
    repeat: u32,
    asked: bool,
    open: Option<String>,
}

impl Default for RunsPanel {
    fn default() -> Self {
        Self {
            file: serde_json::from_str(SCENARIOS).unwrap_or_default(),
            scenarios: BTreeSet::new(),
            models: BTreeSet::from([("script".to_owned(), String::new())]),
            repeat: 1,
            asked: false,
            open: None,
        }
    }
}

fn list(v: &Value) -> &[Value] {
    v.as_array().map(Vec::as_slice).unwrap_or_default()
}

fn text<'a>(v: &'a Value, key: &str) -> &'a str {
    v[key].as_str().unwrap_or_default()
}

/// How a model is called in the lists.
fn model_name(provider: &str, model: &str) -> String {
    match provider {
        "toy" => "As the toy chooses".into(),
        "script" => "No model".into(),
        _ => format!("{provider} · {}", model.rsplit('/').next().unwrap_or(model)),
    }
}

impl RunsPanel {
    /// The request of `scenario-run-v1`.
    fn plan(&self) -> Value {
        let scenarios: Vec<&Value> = list(&self.file["scenarios"])
            .iter()
            .filter(|s| self.scenarios.contains(text(s, "id")))
            .collect();
        let models: Vec<Value> = self
            .models
            .iter()
            .map(|(provider, model)| json!({ "provider": provider, "model": model }))
            .collect();
        json!({ "scenarios": scenarios, "models": models, "repeat": self.repeat, "everyTurn": false, "patient": true })
    }

    pub(crate) fn show(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        if !self.asked {
            self.asked = true;
            remote.send(Command::RunModels);
        }
        let ui_height = (ui.ctx().content_rect().height() - 100.0).max(200.0);
        ui.columns(2, |columns| {
            let [left, right] = columns else { return };
            ScrollArea::vertical()
                .id_salt("plan")
                .max_height(ui_height)
                .show(left, |ui| self.show_plan(ui, remote, view));
            ScrollArea::vertical()
                .id_salt("records")
                .max_height(ui_height)
                .show(right, |ui| self.show_records(ui, remote, view));
        });
    }

    fn show_plan(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        for group in list(&self.file["groups"]) {
            CollapsingHeader::new(text(group, "title"))
                .default_open(true)
                .show(ui, |ui| {
                    for s in list(&self.file["scenarios"])
                        .iter()
                        .filter(|s| s["group"] == group["id"])
                    {
                        let id = text(s, "id");
                        let mut on = self.scenarios.contains(id);
                        let label = format!("{} ({})", text(s, "title"), text(s, "lang"));
                        if ui
                            .checkbox(&mut on, label)
                            .on_hover_text(text(s, "about"))
                            .changed()
                        {
                            if on {
                                self.scenarios.insert(id.to_owned());
                            } else {
                                self.scenarios.remove(id);
                            }
                        }
                    }
                });
        }
        ui.separator();
        ui.label(RichText::new("Models").strong());
        let special = [("script", ""), ("toy", "")];
        let found = view
            .runs
            .models
            .iter()
            .map(|m| (text(m, "provider"), text(m, "model")));
        for (provider, model) in special.into_iter().chain(found) {
            let key = (provider.to_owned(), model.to_owned());
            let mut on = self.models.contains(&key);
            if ui.checkbox(&mut on, model_name(provider, model)).changed() {
                if on {
                    self.models.insert(key);
                } else {
                    self.models.remove(&key);
                }
            }
        }
        if view.runs.asking {
            ui.weak("Asking which models there are…");
        }
        for problem in &view.runs.problems {
            ui.weak(problem);
        }
        ui.add(Slider::new(&mut self.repeat, 1..=10).text("times each"));
        ui.horizontal(|ui| {
            let ready = !self.scenarios.is_empty() && !self.models.is_empty() && !view.runs.running;
            if ui.add_enabled(ready, Button::new("Play")).clicked() {
                remote.send(Command::RunStart(self.plan()));
            }
            if view.runs.running && ui.button("Stop").clicked() {
                remote.send(Command::RunStop);
            }
            ui.weak(&view.runs.progress);
        });
    }

    fn show_records(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        ui.label(RichText::new("Results, newest first").strong());
        if view.runs.records.is_empty() {
            ui.weak("Nothing has been played yet.");
        }
        for record in view.runs.records.iter() {
            let head = &record["head"];
            let id = text(head, "id");
            let (passed, checks) = (
                head["passed"].as_i64().unwrap_or(0),
                head["checks"].as_i64().unwrap_or(0),
            );
            let model = model_name(text(&head["llm"], "provider"), text(&head["llm"], "model"));
            let title = format!(
                "{passed}/{checks} · {} · {model}",
                text(&head["scenario"], "title")
            );
            let title = RichText::new(title);
            let title = if passed < checks {
                title.color(Color32::from_rgb(207, 138, 22))
            } else {
                title
            };
            let open = self.open.as_deref() == Some(id);
            if ui.selectable_label(open, title).clicked() {
                self.open = (!open).then(|| id.to_owned());
            }
            if open {
                ui.indent(id, |ui| {
                    show_record(ui, record);
                    if ui.small_button("Delete this result").clicked() {
                        remote.send(Command::RunForget(id.to_owned()));
                    }
                });
            }
        }
    }
}

fn show_record(ui: &mut Ui, record: &Value) {
    ui.label(format!("Toy: {}", text(record, "opening")));
    for turn in list(&record["turns"]) {
        let child = if turn["silence"] == true {
            "(says nothing)"
        } else {
            text(turn, "child")
        };
        ui.label(RichText::new(format!("Child: {child}")).strong());
        ui.label(format!("Toy: {}", text(turn, "toy")));
        for check in list(&turn["checks"]).iter().filter(|c| c["ok"] == false) {
            let got = check["got"]
                .as_str()
                .map_or_else(|| check["got"].to_string(), str::to_owned);
            ui.colored_label(
                Color32::from_rgb(207, 138, 22),
                format!("Expected {}, got {got}", text(check, "what")),
            );
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_plan_holds_whole_scenarios_and_the_chosen_models() {
        let mut panel = RunsPanel::default();
        panel.scenarios.insert("first-meeting-ru".into());
        let plan = panel.plan();
        assert_eq!(list(&plan["scenarios"]).len(), 1);
        assert!(!list(&plan["scenarios"][0]["turns"]).is_empty());
        assert_eq!(
            plan["models"],
            json!([{ "provider": "script", "model": "" }])
        );
    }
}
