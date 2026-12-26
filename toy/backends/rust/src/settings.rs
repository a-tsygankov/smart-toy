//! What a person chose in the window, kept between starts.

use serde::{Deserialize, Serialize};

/// The characters: a 3D number, or the flat plush face.
pub const CHARACTERS: [(&str, &str); 4] = [
    ("trumbo", "Trumbo · 3D"),
    ("piko", "Piko · 3D"),
    ("momo", "Momo · 3D"),
    ("plush", "Plush face"),
];
pub const MATERIALS: [(i32, &str); 5] = [
    (0, "Plush fabric"),
    (1, "Long fur"),
    (2, "Smooth skin"),
    (4, "Velvet"),
    (6, "Short fur"),
];
pub const MOVEMENTS: [&str; 9] = [
    "Automatic",
    "Stand on rear paws",
    "Wave one paw",
    "Gesture with both paws",
    "Jump",
    "Trumpet",
    "Dance",
    "Wave an ear",
    "Peekaboo with ears",
];
pub const PREVIEWS: [&str; 12] = [
    "Live toy",
    "Listening",
    "Thinking",
    "Speaking",
    "Sleepy",
    "Happy",
    "Excited",
    "Surprised",
    "Sad",
    "Curious",
    "Caring",
    "Singing",
];
pub const BANDS: [(&str, &str); 6] = [
    ("", "From the age"),
    ("2", "2"),
    ("3-4", "3–4"),
    ("5-6", "5–6"),
    ("7-8", "7–8"),
    ("9-10+", "9–10+"),
];
/// Semitones, as in `voices.hpp`.
pub const THEMES: [(&str, &str); 3] = [
    ("auto", "As this computer"),
    ("light", "Light"),
    ("dark", "Dark"),
];
pub const PITCH: std::ops::RangeInclusive<i32> = -4..=12;

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    pub lang: String,
    pub character: String,
    pub material: i32,
    pub detailed: bool,
    pub rotation: f32,
    pub auto_rotate: bool,
    /// Voice ids; empty: the first that speaks the language.
    pub voice_ru: String,
    pub voice_en: String,
    pub pitch: i32,
    pub muted: bool,
    /// Colours of the window: one of [`THEMES`].
    pub theme: String,
    /// The picture is small, for more room to read.
    pub folded: bool,
    /// These two start afresh every time.
    #[serde(skip)]
    pub movement: i32,
    #[serde(skip)]
    pub preview: i32,
}

impl Default for Settings {
    fn default() -> Self {
        Self {
            lang: "ru".into(),
            character: "trumbo".into(),
            material: 1,
            detailed: true,
            rotation: 18.0,
            auto_rotate: false,
            voice_ru: String::new(),
            voice_en: String::new(),
            pitch: 3,
            muted: false,
            theme: "auto".into(),
            folded: false,
            movement: 0,
            preview: 0,
        }
    }
}

impl Settings {
    /// Reads saved settings; what is missing or damaged gets its default.
    #[must_use]
    pub fn parse(json: Option<&str>) -> Self {
        let mut s: Self = json
            .and_then(|j| serde_json::from_str(j).ok())
            .unwrap_or_default();
        s.pitch = s.pitch.clamp(*PITCH.start(), *PITCH.end());
        if !CHARACTERS.iter().any(|(id, _)| *id == s.character) {
            s.character = Self::default().character;
        }
        if s.lang != "en" {
            s.lang = "ru".into();
        }
        s
    }

    /// The number of a 3D character, or none for the flat face.
    #[must_use]
    pub fn companion(&self) -> Option<i32> {
        CHARACTERS
            .iter()
            .position(|(id, _)| *id == self.character)
            .filter(|i| *i < 3)
            .and_then(|i| i32::try_from(i).ok())
    }

    pub fn voice_mut(&mut self, lang: &str) -> &mut String {
        if lang == "en" {
            &mut self.voice_en
        } else {
            &mut self.voice_ru
        }
    }

    #[must_use]
    pub fn voice(&self, lang: &str) -> &str {
        if lang == "en" {
            &self.voice_en
        } else {
            &self.voice_ru
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn damaged_or_old_settings_still_start() {
        assert_eq!(Settings::parse(Some("{broken")), Settings::default());
        let s = Settings::parse(Some(r#"{"lang":"en","pitch":99,"character":"gone"}"#));
        assert_eq!(
            (s.lang.as_str(), s.pitch, s.character.as_str()),
            ("en", 12, "trumbo")
        );
    }

    #[test]
    fn the_plush_face_is_not_a_3d_character() {
        let mut s = Settings::default();
        assert_eq!(s.companion(), Some(0));
        s.character = "plush".into();
        assert_eq!(s.companion(), None);
    }
}
