//! The panel with what the toy knows: the child, the numbers, the toy as a
//! file and the marks it learns from (`web/public/toy-state.js`).

use std::fmt::Write as _;

use eframe::egui::{Frame, Grid, Ui};
use serde_json::Value;
use time::OffsetDateTime;

use crate::hints;
use crate::look::{self, Look, bold};
use crate::session::{Command, Offer, Offered, Remote, View};

/// Choices of the panel.
#[derive(Default)]
pub struct KnowledgePanel {
    /// Move all dates of a loaded toy.
    as_if_now: bool,
    /// The offer the box shows, to set the switch once for each.
    shown: Option<Offer>,
    /// The mark to be removed with the next press.
    sure: Option<(usize, String)>,
}

fn text<'a>(v: &'a Value, key: &str) -> &'a str {
    v[key].as_str().unwrap_or_default()
}

fn number(v: &Value, key: &str) -> i64 {
    v[key].as_i64().unwrap_or(0)
}

fn count(n: i64, one: &str) -> String {
    format!("{n} {one}{}", if n == 1 { "" } else { "s" })
}

/// "Маша and Пушистик": who a memory is about.
fn who(about: &Value) -> String {
    let child = match text(about, "child") {
        "" => "a child without a name yet",
        name => name,
    };
    match text(about, "toy") {
        "" => child.to_owned(),
        toy => format!("{child} and {toy}"),
    }
}

fn contents(about: &Value) -> String {
    format!(
        "{}, {} about the child, {} played, {}",
        count(number(about, "facts"), "fact"),
        count(number(about, "about"), "answer"),
        count(number(about, "games"), "game"),
        count(number(about, "marks"), "mark"),
    )
}

/// When it was saved, by the toy's clock.
fn when(about: &Value) -> String {
    let at = text(about, "at").replace('T', " ");
    let ago = match number(about, "minutesAgo") {
        m if m < 0 => return format!("{at}, which is later than now"),
        m if m < 60 => count(m, "minute"),
        m if m < 48 * 60 => count(m / 60, "hour"),
        m => count(m / 1440, "day"),
    };
    format!("{at}, {ago} ago")
}

fn game(id: &str) -> String {
    match id {
        "riddle" => "riddles",
        "number" => "guess the number",
        "animal" => "guess the animal",
        "song" => "songs",
        "tune" => "guess the tune",
        "story" => "making up a story",
        "pretend" => "pretend play",
        "eat" => "eat it or not",
        "child_riddle" => "the child's own riddles",
        "chain" => "animal chain",
        "three" => "name three",
        "picnic" => "I'm going on a picnic",
        "odd" => "odd one out",
        "sounds" => "words on a sound",
        "twenty" => "twenty questions",
        "rule" => "the secret rule",
        "spell" => "spelling",
        "activities" => "things done",
        other => return other.replace('_', " "),
    }
    .to_owned()
}

/// The first five of `[["id", times], …]`.
fn most(all: &Value) -> String {
    let all = all.as_array().map(Vec::as_slice).unwrap_or_default();
    let mut words = all
        .iter()
        .take(5)
        .map(|g| format!("{} {}", game(g[0].as_str().unwrap_or_default()), g[1]))
        .collect::<Vec<_>>()
        .join(", ");
    if all.len() > 5 {
        let _ = write!(words, ", {} more", all.len() - 5);
    }
    words
}

/// The toy's memory in numbers.
fn numbers(s: &Value) -> Vec<(&'static str, String)> {
    let or_dash = |s: String| if s.is_empty() { "–".to_owned() } else { s };
    let kinds = [
        ("real", "true now"),
        ("over", "over by now"),
        ("past", "no longer true"),
        ("imagined", "made up in play"),
        ("concerns", "for a grown-up"),
    ]
    .iter()
    .filter(|(key, _)| number(s, key) > 0)
    .map(|(key, words)| format!("{} {words}", number(s, key)))
    .collect::<Vec<_>>()
    .join(", ");
    let games = s["games"].as_array().map(Vec::as_slice).unwrap_or_default();
    let played: i64 = games.iter().filter_map(|g| g[1].as_i64()).sum();
    let (alone, helped, told) = (
        number(s, "sumsAlone"),
        number(s, "sumsHelped"),
        number(s, "sumsTold"),
    );
    vec![
        ("Remembers since", or_dash(text(s, "since").to_owned())),
        ("Last talk", or_dash(text(s, "lastTalk").replace('T', " "))),
        (
            "Facts",
            format!(
                "{} of {} it can hold",
                number(s, "facts"),
                number(s, "most")
            ),
        ),
        ("Kinds of facts", or_dash(kinds)),
        ("Topics", or_dash(most(&s["topics"]))),
        ("New this week", number(s, "week").to_string()),
        ("Kept by a grown-up", number(s, "kept").to_string()),
        (
            "Answers about the child",
            format!(
                "{}, in {} of {} fields",
                number(s, "about"),
                number(s, "fields"),
                number(s, "fieldsAll")
            ),
        ),
        (
            "Games",
            or_dash(if played > 0 {
                format!("{played}: {}", most(&s["games"]))
            } else {
                String::new()
            }),
        ),
        (
            "Sums",
            or_dash(if alone + helped + told > 0 {
                format!(
                    "{}: {alone} alone, {helped} with help, {told} told. {} will come back",
                    alone + helped + told,
                    number(s, "sumsWaiting")
                )
            } else {
                String::new()
            }),
        ),
        ("Marks it learns from", number(s, "marks").to_string()),
        (
            "Size",
            format!("{:.1} KB", number(s, "bytes") as f64 / 1024.0),
        ),
    ]
}

/// `toy-Маша-2026-12-24.json`, with nothing a file system refuses.
fn file_name(child: &str, day: &str) -> String {
    let child: String = child
        .chars()
        .map(|c| if c.is_alphanumeric() { c } else { '-' })
        .take(40)
        .collect();
    let child = child.trim_matches('-');
    if child.is_empty() {
        format!("toy-{day}.json")
    } else {
        format!("toy-{child}-{day}.json")
    }
}

fn table(ui: &mut Ui, id: &str, rows: impl IntoIterator<Item = (&'static str, String)>) {
    Grid::new(id).num_columns(2).striped(true).show(ui, |ui| {
        for (label, value) in rows {
            hints::on(ui.label(label), label);
            ui.add(eframe::egui::Label::new(value).wrap());
            ui.end_row();
        }
    });
}

impl KnowledgePanel {
    pub(crate) fn show(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        look::group(ui, "About the child", true, |ui| show_child(ui, view));
        let stats = &view.knowledge.stats;
        if stats.is_object() {
            look::group(ui, "In numbers", false, |ui| {
                table(ui, "numbers", numbers(stats));
            });
        }
        look::group(ui, "The toy as a file", true, |ui| {
            self.show_file(ui, remote, view);
        });
        look::group(ui, "Marks the toy learns from", true, |ui| {
            self.show_marks(ui, remote, view);
        });
    }

    fn show_file(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        ui.weak(
            "One file with everything the toy knows: facts, games, dates and marks. \
             It also holds the child's worries, so keep it like a diary.",
        );
        ui.horizontal_wrapped(|ui| {
            if look::chip(ui, "Save to a file", false).clicked() {
                let now = OffsetDateTime::now_local().unwrap_or_else(|_| OffsetDateTime::now_utc());
                let to = rfd::FileDialog::new()
                    .set_file_name(file_name(&view.status.child, &now.date().to_string()))
                    .add_filter("A saved toy", &["json"])
                    .save_file();
                if let Some(path) = to {
                    remote.send(Command::SaveToy(path));
                }
            }
            if look::chip(ui, "Load from a file…", false).clicked()
                && let Some(path) = rfd::FileDialog::new()
                    .add_filter("A saved toy", &["json"])
                    .pick_file()
            {
                remote.send(Command::Offer(Offer::Load(path)));
            }
            if view.knowledge.earlier.is_object()
                && look::chip(ui, "Bring back the earlier toy…", false).clicked()
            {
                remote.send(Command::Offer(Offer::Undo));
            }
            if look::chip(ui, "Start over…", false).clicked() {
                remote.send(Command::Offer(Offer::Forget));
            }
        });
        match &view.knowledge.offered {
            Some(offered) => self.show_offer(ui, remote, offered),
            None => self.shown = None,
        }
    }

    fn show_offer(&mut self, ui: &mut Ui, remote: &Remote, offered: &Offered) {
        let about = &offered.about;
        if self.shown.as_ref() != Some(&offered.what) {
            self.shown = Some(offered.what.clone());
            // Dates still to come would confuse the toy.
            self.as_if_now = number(about, "minutesAgo") < 0;
        }
        let (title, inside, button) = match offered.what {
            Offer::Load(_) => (
                who(about),
                format!("{}. Saved {}.", contents(about), when(about)),
                "Replace the toy's memory",
            ),
            Offer::Undo => (
                format!("The earlier toy: {}", who(about)),
                format!("{}. Kept {}.", contents(about), when(about)),
                "Bring it back",
            ),
            Offer::Forget => (
                "A toy that knows nobody".to_owned(),
                "It says hello and asks for a name, as on the first day. Topics to avoid stay."
                    .to_owned(),
                "Forget everything and start over",
            ),
        };
        let load = matches!(offered.what, Offer::Load(_));
        Frame::new()
            .fill(Look::of(ui).sunk)
            .corner_radius(12)
            .inner_margin(12)
            .show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.label(bold(title));
                ui.label(inside);
                if load {
                    look::toggle(ui, "Move all dates to now", &mut self.as_if_now);
                }
                ui.label(if offered.now.is_object() {
                    format!(
                        "This replaces what the toy knows now: {}, {}. You can bring that back for seven days.",
                        who(&offered.now),
                        contents(&offered.now)
                    )
                } else {
                    "The toy knows nobody yet, so nothing is lost.".to_owned()
                });
                if look::primary(ui, button, true).clicked() {
                    remote.send(Command::Accept(load && self.as_if_now));
                }
                if look::chip(ui, "Cancel", false).clicked() {
                    remote.send(Command::Decline);
                }
            });
    }

    fn show_marks(&mut self, ui: &mut Ui, remote: &Remote, view: &View) {
        if view.knowledge.notes.is_empty() {
            ui.weak("No marks yet. Use the flag beside any of the toy's lines.");
        }
        for (index, m) in view.knowledge.notes.iter().enumerate() {
            ui.push_id(index, |ui| {
                let child = if m.child.is_empty() {
                    "family"
                } else {
                    &m.child
                };
                let off = if m.active { "" } else { " · off" };
                ui.label(bold(format!("{}{off}", m.reason)));
                ui.weak(format!("{} · {child} · band {}", m.day, m.band));
                ui.label(format!("“{}”", m.line));
                if !m.note.is_empty() {
                    ui.label(format!("Note: {}", m.note));
                }
                if !m.better.is_empty() {
                    ui.label(format!("Better: “{}”", m.better));
                }
                ui.horizontal(|ui| {
                    let change = |remove| Command::Note {
                        index,
                        line: m.line.clone(),
                        remove,
                    };
                    let switch = if m.active { "Switch off" } else { "Switch on" };
                    if look::chip(ui, switch, false).clicked() {
                        self.sure = None;
                        remote.send(change(false));
                    }
                    let this = Some((index, m.line.clone()));
                    let sure = self.sure == this;
                    if look::chip(ui, if sure { "Sure? Delete" } else { "Delete" }, sure).clicked()
                    {
                        if sure {
                            self.sure = None;
                            remote.send(change(true));
                        } else {
                            self.sure = this;
                        }
                    }
                });
            });
            ui.separator();
        }
    }
}

fn show_child(ui: &mut Ui, view: &View) {
    let p = &view.details["profile"];
    table(
        ui,
        "profile",
        [
            ("Child", "child"),
            ("Toy's name", "toy"),
            ("Age", "age"),
            ("Birthday", "birthday"),
            ("Favourite colour", "colour"),
            ("Favourite animal", "animal"),
            ("Talks as for", "band"),
        ]
        .map(|(label, key)| {
            let value = match &p[key] {
                Value::String(s) if !s.is_empty() => s.clone(),
                Value::Number(n) if n.as_i64() != Some(0) => n.to_string(),
                _ => "not known yet".into(),
            };
            (label, value)
        }),
    );
    let memories = p["memories"]
        .as_array()
        .map(Vec::as_slice)
        .unwrap_or_default();
    if memories.is_empty() {
        ui.weak("No other memories yet.");
    }
    for m in memories {
        ui.label(format!("• {} ({})", text(m, "text"), text(m, "day")));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn a_file_is_named_after_the_child_and_the_day() {
        assert_eq!(file_name("Маша", "2026-12-24"), "toy-Маша-2026-12-24.json");
        assert_eq!(file_name("../a b", "2026-12-24"), "toy-a-b-2026-12-24.json");
        assert_eq!(file_name("", "2026-12-24"), "toy-2026-12-24.json");
    }

    #[test]
    fn a_saved_toy_is_told_in_words() {
        let about = json!({ "child": "Маша", "toy": "", "facts": 1, "about": 2, "games": 0, "marks": 0,
            "at": "2026-12-24T10:00", "minutesAgo": 150 });
        assert_eq!(who(&about), "Маша");
        assert_eq!(
            contents(&about),
            "1 fact, 2 answers about the child, 0 games played, 0 marks"
        );
        assert_eq!(when(&about), "2026-12-24 10:00, 2 hours ago");
    }

    #[test]
    fn an_empty_toy_has_numbers_too() {
        let rows = numbers(&json!({ "facts": 0, "most": 200, "games": [], "topics": [] }));
        assert_eq!(rows[2].1, "0 of 200 it can hold");
        assert_eq!(rows[8].1, "–");
    }
}
