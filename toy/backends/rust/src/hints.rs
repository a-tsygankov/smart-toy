//! Short explanations shown over a control, in English or Russian. The words
//! are those of the browser simulators, read from their own files.

use std::collections::HashMap;
use std::sync::LazyLock;

use eframe::egui::{Context, Id, Response};

static TOY: &str = include_str!("../../../../web/public/toy-hints.js");
static WINDOW: &str = include_str!("../../../../sim-ui/src/hint-words.ts");

/// The choices of the setting.
pub const LANGUAGES: [(&str, &str); 3] = [("en", "English"), ("ru", "Русский"), ("off", "Off")];

struct Hint {
    en: String,
    ru: String,
}

/// What explains the control with this label: a list of the files and a key in it.
#[rustfmt::skip]
const LABELS: [(&str, &str); 101] = [
    ("Voice and language", "GROUP.talk"), ("Looks", "GROUP.looks"), ("The child", "GROUP.child"),
    ("The toy's body", "GROUP.body"), ("This window", "UI.windowGroup"),
    ("Language", "SET.lang"), ("Russian voice", "SET.voice"), ("English voice", "SET.voice"),
    ("Pitch, semitones", "SET.pitch"), ("Favourite voices", "SET.favourite"),
    ("Hear the voice", "SET.tryVoice"), ("Keep as a favourite", "SET.keepVoice"),
    ("Character", "SET.character"), ("Face", "SET.face"), ("Screen", "SET.screen"),
    ("Coat", "SET.material"), ("Movement", "SET.movement"), ("Show as if", "SET.preview"),
    ("Detailed picture", "SET.quality"), ("Turn slowly", "SET.autoRotate"),
    ("Turned by", "SET.rotation"), ("Draw with", "SET.drawing"), ("Drawn by", "SET.drawnBy"),
    ("Small moods of its own", "SET.lively"), ("Talk as for age", "SET.band"),
    ("In use now", "SET.bandNow"), ("Use the LLM", "SET.llmOn"),
    ("Battery", "SET.battery"), ("Charging", "SET.charging"), ("Temperature", "SET.temperature"),
    ("Camera shutter closed", "SET.shutter"), ("Shake the toy", "SET.shake"),
    ("Long silent hold", "SET.hold"),
    ("Colours", "UI.theme"), ("Popup hints", "UI.hintLang"), ("Version", "UI.version"),
    ("Settings", "UI.settings"), ("Help", "UI.help"), ("Close", "UI.close"),
    ("Memory and marks", "SHEET.memory"), ("Conversations", "SHEET.scenarios"),
    ("Fold the picture", "UI.fold"), ("Unfold the picture", "UI.fold"),
    ("Enlarge the picture", "UI.grow"), ("Back to the talk", "UI.shrink"),
    ("Hold to talk", "UI.talk"), ("Stop", "UI.stop"), ("Mute", "UI.mute"), ("Send", "UI.send"),
    ("Toy", "HEALTH.state"), ("Mood", "HEALTH.mood"), ("Change model", "ACTION.change"),
    ("Language model", "GROUP.model"), ("In use", "SET.llmNow"),
    ("Default models", "LLM.usual"), ("Automatic: the usual order", "LLM.auto"),
    ("Ask first", "LLM.pick"), ("My own server", "LLM.own"), ("Address", "LLM.address"),
    ("Model name", "LLM.model"), ("API key", "LLM.key"), ("Test", "LLM.test"),
    ("Forget the saved key", "LLM.forget"), ("Save the choice", "LLM.save"),
    ("LLM", "HEALTH.llm"),
    ("Microphone", "HEALTH.mic"), ("Voice", "HEALTH.voice"), ("Memory", "HEALTH.saving"),
    ("Too hard", "TOPIC.too_hard"), ("Too easy", "TOPIC.too_easy"), ("Scary", "TOPIC.scary"),
    ("Rude", "TOPIC.rude"), ("Not funny", "TOPIC.not_funny"),
    ("Wrong for the age", "TOPIC.wrong_for_age"), ("Wrong fact", "TOPIC.wrong_fact"),
    ("Other", "TOPIC.other"), ("Misheard or voice", "TOPIC.speech"),
    ("What the toy did", "TOPIC.behaviour"), ("Something broke", "TOPIC.bug"),
    ("An idea", "TOPIC.idea"),
    ("About the child", "KNOW.about"), ("Child", "KNOW.Child"), ("Toy's name", "KNOW.Toy's name"),
    ("Age", "KNOW.Age"), ("Favourite colour", "KNOW.Colour"), ("Favourite animal", "KNOW.Animal"),
    ("Talks as for", "SET.bandNow"), ("Marks the toy learns from", "KNOW.marks"),
    ("Switch off", "KNOW.toggle"), ("Switch on", "KNOW.toggle"), ("Delete", "KNOW.remove"),
    ("In numbers", "STATE.stats"), ("The toy as a file", "STATE.title"),
    ("Save to a file", "STATE.save"), ("Load from a file…", "STATE.load"),
    ("Bring back the earlier toy…", "STATE.undo"), ("Start over…", "STATE.forget"),
    ("Move all dates to now", "STATE.move"), ("Replace the toy's memory", "STATE.replace"),
    ("Cancel", "STATE.cancel"), ("Bring it back", "STATE.undo"),
];

static HINTS: LazyLock<HashMap<String, Hint>> = LazyLock::new(|| {
    let mut all = HashMap::new();
    read(TOY, &mut all);
    read(WINDOW, &mut all);
    all
});

/// The text in double quotes at the start, and what follows it.
fn quoted(text: &str) -> Option<(String, &str)> {
    let mut words = serde_json::Deserializer::from_str(text).into_iter::<String>();
    let word = words.next()?.ok()?;
    Some((word, &text[words.byte_offset()..]))
}

/// Finds every `key: hint("English", "Russian")` in the `export const LIST`s.
fn read(file: &str, all: &mut HashMap<String, Hint>) {
    for part in file.split("export const ").skip(1) {
        let list = part.split([' ', ':', '=']).next().unwrap_or_default();
        for (at, call) in part.match_indices(": hint(") {
            let before = &part[..at];
            let key = match before.strip_suffix('"') {
                Some(b) => b.rsplit('"').next(),
                None => before
                    .rsplit(|c: char| !(c.is_alphanumeric() || c == '_'))
                    .next(),
            };
            let hint = quoted(&part[at + call.len()..]).and_then(|(en, rest)| {
                let (ru, _) = quoted(rest.trim_start().strip_prefix(',')?.trim_start())?;
                Some(Hint { en, ru })
            });
            if let (Some(key), Some(hint)) = (key, hint) {
                all.insert(format!("{list}.{key}"), hint);
            }
        }
    }
}

fn hint(label: &str) -> Option<&'static Hint> {
    match LABELS.iter().find(|(l, _)| *l == label) {
        Some((_, key)) => HINTS.get(*key),
        // The memory in numbers has the same labels as the page.
        None => HINTS.get(&format!("STAT.{label}")),
    }
}

fn setting() -> Id {
    Id::unique("hint language")
}

/// Which of [`LANGUAGES`] the hints are in from now on.
pub fn choose(ctx: &Context, language: &str) {
    ctx.data_mut(|d| d.insert_temp(setting(), language.to_owned()));
}

/// Shows the hint of the control with this label, if it has one.
pub fn on(response: Response, label: &str) -> Response {
    let language: Option<String> = response.ctx.data(|d| d.get_temp(setting()));
    let Some(hint) = hint(label) else {
        return response;
    };
    match language.as_deref() {
        Some("off") => response,
        Some("ru") => response.on_hover_text(&hint.ru),
        _ => response.on_hover_text(&hint.en),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_label_has_its_hint_in_both_languages() {
        for (label, key) in LABELS {
            let hint = HINTS
                .get(key)
                .unwrap_or_else(|| panic!("{label}: no {key}"));
            assert!(
                hint.en.is_ascii() || hint.en.contains(['–', '°', '“', '’']),
                "{key}: {}",
                hint.en
            );
            assert!(
                hint.ru.contains(|c| ('а'..='я').contains(&c)),
                "{key}: {}",
                hint.ru
            );
        }
        assert!(HINTS.contains_key("STAT.Last talk"));
    }
}
